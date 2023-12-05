/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include "esp_cpu.h"
#include "esp_tee.h"

#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"

#include <mbedtls/entropy.h>
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/ecdsa.h>
#include <mbedtls/error.h>

#include "esp_flash.h"
#include "esp_efuse.h"
#include "soc/efuse_reg.h"

#include "esp_secure_enclave.h"
#include "esp_tee_flash.h"
#include "secure_service_num.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

#define ALIGN_UP(num, align) (((num) + ((align) - 1)) & ~((align) - 1))

#define SECURE_ENCLAVE_SIZE                 2048
#define FLASH_SECTOR_SIZE                   4096
#define GCM_KEY_SIZE_BITS                   256

// Optimal IV length
#define IV_LEN                              12
// Optimal TAG length
#define TAG_LEN                             16
// AAD length
#define AAD_BUF_LEN                         16

#define MAX_SLOT_ID                         15          // (2048 / (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t))

typedef struct {
    uint16_t owner_id;
    uint16_t slot_id;
    uint8_t reserved[2];
    uint8_t iv[IV_LEN];
    uint8_t tag[TAG_LEN];
    uint16_t data_len;
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_enc_metadata_t;

typedef struct {
    uint32_t curve;
    uint8_t priv_key[MAX_ECDSA_SUPPORTED_KEY_LEN];
    uint8_t pub_key[2 * MAX_ECDSA_SUPPORTED_KEY_LEN];
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_enc_key_t;

_Static_assert(sizeof(sec_enc_metadata_t) == 36, "Incorrect sec_enc_metadata_t size");
_Static_assert(sizeof(sec_enc_key_t) == 100, "Incorrect sec_enc_key_t size");

// Need this buffer to read the flash data and then modify and write it back
// esp_rom_spiflash_write requires that we erase the region before writing to it
// TODO: IDF-7586
static uint8_t tmp_buf[SECURE_ENCLAVE_SIZE];

// AAD buffer
static uint8_t aad_buf[AAD_BUF_LEN];

// Partition for the secure enclave partition
static esp_partition_pos_t part_pos;

static const char *TAG = "secure_enclave";

extern int esp_fill_random(void *buf, size_t len);

/* ---------------------------------------------- Helper APIs ------------------------------------------------- */

static void _get_aes_gcm_key(uint8_t *key_buf)
{
    uint32_t *key = (uint32_t *)key_buf;
    for (int i = 0; i < 8; i++) {
        // Using BLOCK2 because it contains data (calibration data) and not all zeros like other KEY blocks
        key[i] =(*(volatile uint32_t *)(EFUSE_RD_SYS_PART1_DATA0_REG + i * 4));
    }
}

static int rand_func(void *rng_state, unsigned char *output, size_t len)
{
    esp_fill_random(output, len);
    return 0;
}

/* In dual core scenarios, the other core might be executing from flash through cache
 * while this core tries to write to flash, this can raise an exception.
 * Ideally, we should disable cache and block tasks running on the other core (like how its
 * handled in spi_flash) but since TEE doesn't have any knowledge of OS and IPC task we can't do that.
 * Instead, we are halting the other core. This will cause time drift on other CPU
 *
 * This write to flash routine takes around 20-25ms!
 *
 * TODO: IDF-7587
 */
static void manage_other_core_state(bool stall)
{
#if !CONFIG_FREERTOS_UNICORE
    static bool is_cpu_stalled = false;
    if (stall != is_cpu_stalled) {
        uint32_t other_core = esp_cpu_get_core_id() ? 0 : 1;
        if (stall) {
            esp_cpu_stall(other_core);
        } else {
            esp_cpu_unstall(other_core);
        }
        is_cpu_stalled = stall;
    }
#endif
}

static int _secure_enclave_write(uint16_t slot_id, uint8_t *data, size_t len)
{
    int ret = -1;
    uint8_t iv[IV_LEN];
    uint8_t tag[TAG_LEN];
    uint8_t key[GCM_KEY_SIZE_BITS / 8];
    uint8_t out_data[256] = {0};

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);
    _get_aes_gcm_key(key);

    ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, GCM_KEY_SIZE_BITS);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in setting key: %d", ret);
        goto exit;
    }

    // Generate different IV everytime GCM encrypt is called
    esp_fill_random(iv, IV_LEN);

    ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, iv, IV_LEN,
                              aad_buf, AAD_BUF_LEN, data, out_data, TAG_LEN, tag);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in encrypting data: %d", ret);
        goto exit;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Encrypted data", out_data, len, ESP_LOG_DEBUG);
    ESP_LOG_BUFFER_HEX_LEVEL("TAG data", tag, sizeof(tag), ESP_LOG_DEBUG);

    // Currently keeping the owner ID as 0
    sec_enc_metadata_t metadata;
    metadata.owner_id = 0;
    metadata.slot_id = slot_id;
    memcpy(metadata.iv, iv, IV_LEN);
    memcpy(metadata.tag, tag, TAG_LEN);
    metadata.data_len = len;

    uint32_t slot_offset = (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t)) * slot_id;

    manage_other_core_state(true);

    /* ROM flash APIs require the region to be erased before writing to it.
     * For that, we read the entire sector, make changes in read buffer, and then write
     * the entire data back in flash.
     *
     * This opens up a small window when the sector has been erased but the device resets before writing the
     * data back in flash. This can lead to loss of data.
     *
     * TODO: IDF-7586
     */
    ret = esp_tee_flash_read(part_pos.offset, (uint32_t *)tmp_buf, SECURE_ENCLAVE_SIZE, false);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error reading flash contents: %d", ret);
        goto exit;
    }

    memcpy(&tmp_buf[slot_offset], &metadata, sizeof(sec_enc_metadata_t));
    memcpy(&tmp_buf[slot_offset + sizeof(sec_enc_metadata_t)], out_data, len);

    ret = esp_tee_flash_erase_range(part_pos.offset, ALIGN_UP(SECURE_ENCLAVE_SIZE, FLASH_SECTOR_SIZE));
    ret |= esp_tee_flash_write(part_pos.offset, (uint32_t *)tmp_buf, SECURE_ENCLAVE_SIZE, false);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error writing encrypted data: %d", ret);
        goto exit;
    }

exit:
    manage_other_core_state(false);
    mbedtls_gcm_free(&gcm);
    return ret;
}

static int _secure_enclave_read(uint16_t slot_id, uint8_t *data, size_t len)
{
    sec_enc_metadata_t metadata;
    uint32_t slot_offset = (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t)) * slot_id;

    uint8_t key[GCM_KEY_SIZE_BITS / 8];
    uint8_t flash_data[256] = {0};

    manage_other_core_state(true);

    int ret = esp_tee_flash_read(part_pos.offset + slot_offset, (uint32_t *)&metadata, sizeof(sec_enc_metadata_t), false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading metadata: %d", ret);
        goto exit;
    }

    if (len != metadata.data_len) {
        ESP_LOGE(TAG, "Incorrect length: %d (expected %d)", len, metadata.data_len);
        ret = -1;
        goto exit;
    }

    ret = esp_tee_flash_read(part_pos.offset + slot_offset + sizeof(sec_enc_metadata_t), (uint32_t *)flash_data, metadata.data_len, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading data: %d", ret);
        goto exit;
    }

    manage_other_core_state(false);

    ESP_LOG_BUFFER_HEX_LEVEL("Encrypted data", flash_data, len, ESP_LOG_DEBUG);
    ESP_LOG_BUFFER_HEX_LEVEL("TAG data", metadata.tag, TAG_LEN, ESP_LOG_DEBUG);

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);

    _get_aes_gcm_key(key);

    ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, GCM_KEY_SIZE_BITS);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_gcm_auth_decrypt(&gcm, metadata.data_len, metadata.iv, IV_LEN,
            aad_buf, AAD_BUF_LEN, metadata.tag, TAG_LEN, flash_data, data);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in decrypting data: %d", ret);
        goto cleanup;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Decrypted data", data, len, ESP_LOG_DEBUG);

cleanup:
    mbedtls_gcm_free(&gcm);
exit:
    manage_other_core_state(false);
    return ret;
}

/* ---------------------------------------------- Interface APIs ------------------------------------------------- */

void esp_secure_enclave_init(void)
{
    /* Currently, no checks done here.
     * Ideally we should check for "secure_enclave" partition in partition table and do some integrity check
     */
   ESP_LOGI(TAG, "Initializing secure enclave...");
   esp_partition_info_t part_info = {};
   int ret = esp_tee_flash_find_partition(PART_TYPE_DATA, PART_SUBTYPE_DATA_TEE_SEC_ENCLAVE, NULL, &part_info);
   if (ret != 0) {
       ESP_LOGE(TAG, "No secure enclave partition found (%d)", ret);
   } else {
       // Take backup of the partition for future usage
       part_pos = part_info.pos;
   }
}

int esp_secure_enclave_gen_key(uint16_t slot_id)
{
    if (slot_id > MAX_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return -1;
    }

    sec_enc_key_t keyctx;
    ESP_LOGI(TAG, "Generating ECDSA-SECP256R1 private key...");

    mbedtls_ecdsa_context ctxECDSA;
    mbedtls_ecdsa_init(&ctxECDSA);

    int ret = mbedtls_ecdsa_genkey(&ctxECDSA, MBEDTLS_ECP_DP_SECP256R1, rand_func, NULL);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&ctxECDSA.MBEDTLS_PRIVATE(d), keyctx.priv_key, MAX_ECDSA_SUPPORTED_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X)), &keyctx.pub_key[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y)), &keyctx.pub_key[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    keyctx.curve = 0;

    ret = _secure_enclave_write(slot_id, (uint8_t *)&keyctx, sizeof(keyctx));
    if (ret != 0) {
        goto exit;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Private key", keyctx.priv_key, sizeof(keyctx.priv_key), ESP_LOG_DEBUG);

exit:
    mbedtls_ecdsa_free(&ctxECDSA);
    return ret;
}

int esp_secure_enclave_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, uint8_t *out_sign, size_t buf_len)
{
    if (slot_id > MAX_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return -1;
    }

    if (buf_len <  2 * MAX_ECDSA_SUPPORTED_KEY_LEN) {
        ESP_LOGE(TAG, "Insufficient data buffer length");
        return -1;
    }

    sec_enc_key_t keyctx;
    int ret = _secure_enclave_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_enc_key_t));
    if (ret != 0) {
        ESP_LOGE(TAG, "Invalid key");
        return ret;
    }

    mbedtls_mpi r, s;
    mbedtls_ecp_keypair priv_key;
    mbedtls_ecdsa_context sign_ctx;

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    mbedtls_ecp_keypair_init(&priv_key);
    mbedtls_ecdsa_init(&sign_ctx);

    ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &priv_key, keyctx.priv_key, sizeof(keyctx.priv_key));
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_ecdsa_from_keypair(&sign_ctx, &priv_key);
    if (ret != 0) {
        goto exit;
    }

    ESP_LOGI(TAG, "Generating ECDSA-SECP256R1 signature...");

    ret = mbedtls_ecdsa_sign(&sign_ctx.MBEDTLS_PRIVATE(grp), &r, &s, &sign_ctx.MBEDTLS_PRIVATE(d), hash, hlen,
                            rand_func, NULL);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error generating signature: %d", ret);
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&r, &out_sign[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&s, &out_sign[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

exit:
    mbedtls_ecdsa_free(&sign_ctx);
    mbedtls_ecp_keypair_free(&priv_key);
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);

    return ret;
}

int esp_secure_enclave_get_pubkey(uint16_t slot_id, sec_enc_pubkey_t *pubkey)
{
    int ret = -1;
    sec_enc_key_t keyctx;

    if (slot_id > MAX_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return ret;
    }

    ret = _secure_enclave_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_enc_key_t));
    if (ret != 0) {
        ESP_LOGE(TAG, "Invalid key");
        return ret;
    }

    memcpy(pubkey->pub_x, &keyctx.pub_key[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    memcpy(pubkey->pub_y, &keyctx.pub_key[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);

    return ret;
}

int esp_secure_enclave_is_slot_empty(uint16_t slot_id)
{
    if (slot_id > MAX_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return -1;
    }

    sec_enc_metadata_t metadata, blank_metadata;
    memset(&blank_metadata, 0xFF, sizeof(sec_enc_metadata_t));

    uint32_t slot_offset = (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t)) * slot_id;

    manage_other_core_state(true);

    int ret = esp_tee_flash_read(part_pos.offset + slot_offset, (uint32_t *)&metadata, sizeof(sec_enc_metadata_t), false);
    if (ret != 0) {
        goto exit;
    }

    if (memcmp(&metadata, &blank_metadata, sizeof(sec_enc_metadata_t)) && metadata.slot_id == slot_id) {
        ret = -1;
        goto exit;
    }

exit:
    manage_other_core_state(false);
    return ret;
}
