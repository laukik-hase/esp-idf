/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include "esp_cpu.h"
#include "esp_tee.h"

#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"

#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/error.h"

#include "esp_flash.h"
#include "esp_efuse.h"
#include "soc/efuse_reg.h"

#include "esp_tee_random.h"
#include "esp_tee_flash.h"
#include "esp_tee_sec_storage.h"

#include "secure_service_num.h"
#include "esp_rom_sys.h"
#include "esp_log.h"
#include "spi_flash_mmap.h"

#define ALIGN_UP(num, align) (((num) + ((align) - 1)) & ~((align) - 1))

#define SECURE_STORAGE_SIZE                 2048
#define FLASH_SECTOR_SIZE                   4096

#define AES256_GCM_KEY_LEN                  32
#define AES256_GCM_KEY_BITS                 (AES256_GCM_KEY_LEN * 8)
#define AES256_GCM_IV_LEN                   12
#define AES256_GCM_TAG_LEN                  16
#define AES256_GCM_AAD_LEN                  16

#define ECDSA_SECP256R1_KEY_LEN             32

/* Structure to hold metadata for secure storage slots */
typedef struct {
    uint16_t owner_id;                /* Identifier for the owner of this slot */
    uint16_t slot_id;                 /* Unique identifier for this storage slot */
    uint8_t reserved;                 /* Reserved for future use */
    uint8_t iv[AES256_GCM_IV_LEN];    /* Initialization vector for AES-GCM */
    uint8_t tag[AES256_GCM_TAG_LEN];  /* Authentication tag for AES-GCM */
    uint8_t data_type;                /* Type of data stored in this slot */
    uint16_t data_len;                /* Length of the data stored in this slot */
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_stg_metadata_t;

/* Structure to hold ECDSA SECP256R1 key pair */
typedef struct {
    uint8_t priv_key[ECDSA_SECP256R1_KEY_LEN];     /* Private key for ECDSA SECP256R1 */
    uint8_t pub_key[2 * ECDSA_SECP256R1_KEY_LEN];  /* Public key for ECDSA SECP256R1 (X and Y coordinates) */
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_stg_ecdsa_secp256r1_t;

/* Structure to hold AES-256 GCM key and IV */
typedef struct {
    uint8_t key[AES256_GCM_KEY_LEN];  /* Key for AES-256 GCM */
    uint8_t iv[AES256_GCM_IV_LEN];    /* Initialization vector for AES-256 GCM */
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_stg_aes256_gcm_t;

/* Union to hold different types of cryptographic keys */
typedef union {
    sec_stg_ecdsa_secp256r1_t ecdsa_secp256r1;  /* ECDSA SECP256R1 key pair */
    sec_stg_aes256_gcm_t aes256_gcm;            /* AES-256 GCM key and IV */
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_stg_key_t;

_Static_assert(sizeof(sec_stg_metadata_t) == 36, "Incorrect sec_stg_metadata_t size");
_Static_assert(sizeof(sec_stg_key_t) == 96, "Incorrect sec_stg_key_t size");

// Need this buffer to read the flash data and then modify and write it back
// esp_rom_spiflash_write requires that we erase the region before writing to it
// TODO: IDF-7586
static uint8_t tmp_buf[SECURE_STORAGE_SIZE];

// AAD buffer
static uint8_t aad_buf[AES256_GCM_AAD_LEN];

// Partition for the secure storage partition
static esp_partition_pos_t part_pos;

static const char *TAG = "secure_storage";

extern int esp_fill_random(void *buf, size_t len);

/* ---------------------------------------------- Helper APIs ------------------------------------------------- */
#if CONFIG_SECURE_TEE_SEC_STG_KEY_EFUSE_BLK > 9
#error "TEE Secure Storage: Configured eFuse block for encryption key out of range! (see CONFIG_SECURE_TEE_SEC_STG_KEY_EFUSE_BLK)"
#endif

static esp_err_t get_sec_stg_encr_key(uint8_t *key_buf, size_t key_buf_len)
{
    /* NOTE: Key should be of 256-bits strictly */
    if (!key_buf || key_buf_len != AES256_GCM_KEY_LEN) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_efuse_block_t blk = EFUSE_BLK_MAX;

#if CONFIG_SECURE_TEE_SEC_STG_MODE_RELEASE
    blk = (esp_efuse_block_t)(CONFIG_SECURE_TEE_SEC_STG_KEY_EFUSE_BLK);
    if (blk < EFUSE_BLK_KEY0 || blk >= EFUSE_BLK_KEY_MAX) {
        ESP_LOGE(TAG, "Invalid eFuse block - %d", blk);
        return ESP_ERR_INVALID_ARG;
    }

    esp_efuse_purpose_t blk_purpose = esp_efuse_get_key_purpose(blk);
    if (blk_purpose != ESP_EFUSE_KEY_PURPOSE_USER) {
        ESP_LOGE(TAG, "Invalid eFuse block purpose - %d", blk_purpose);
        return ESP_ERR_INVALID_STATE;
    }
#else
    blk = EFUSE_BLK2;
#endif

    memset(key_buf, 0x00, key_buf_len);
    esp_err_t err = esp_efuse_read_block(blk, key_buf, 0, key_buf_len * 8);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read eFuse block (err - %d)", err);
        return err;
    }

    /* Check if eFuse is empty */
    uint8_t empty_key_buf[AES256_GCM_KEY_LEN] = {0};
    if (memcmp(empty_key_buf, key_buf, key_buf_len) == 0) {
        ESP_LOGE(TAG, "All-zeroes key read from eFuse");
        return ESP_FAIL;
    }

    return ESP_OK;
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

static esp_err_t secure_storage_write(uint16_t slot_id, uint8_t *data, size_t len, uint8_t type)
{
    uint8_t iv[AES256_GCM_IV_LEN];
    uint8_t tag[AES256_GCM_TAG_LEN];
    uint8_t key[AES256_GCM_KEY_LEN];
    uint8_t out_data[256] = {0};

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);

    esp_err_t err = get_sec_stg_encr_key(key, sizeof(key));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch key from eFuse!");
        goto exit;
    }

    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, AES256_GCM_KEY_BITS);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in setting key: %d", ret);
        err = ESP_FAIL;
        goto exit;
    }

    // Generate different IV everytime GCM encrypt is called
    esp_fill_random(iv, AES256_GCM_IV_LEN);

    ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, iv, AES256_GCM_IV_LEN,
                                    aad_buf, AES256_GCM_AAD_LEN, data, out_data, AES256_GCM_TAG_LEN, tag);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in encrypting data: %d", ret);
        err = ESP_FAIL;
        goto exit;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Encrypted data", out_data, len, ESP_LOG_DEBUG);
    ESP_LOG_BUFFER_HEX_LEVEL("TAG data", tag, sizeof(tag), ESP_LOG_DEBUG);

    // Currently keeping the owner ID as 0
    sec_stg_metadata_t metadata;
    metadata.owner_id = 0;
    metadata.slot_id = slot_id;
    memcpy(metadata.iv, iv, AES256_GCM_IV_LEN);
    memcpy(metadata.tag, tag, AES256_GCM_TAG_LEN);
    metadata.data_type = type;
    metadata.data_len = len;

    uint32_t slot_offset = (sizeof(sec_stg_metadata_t) + sizeof(sec_stg_key_t)) * slot_id;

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
    ret = esp_tee_flash_read(part_pos.offset, (uint32_t *)tmp_buf, SECURE_STORAGE_SIZE, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading flash contents: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }

    memcpy(&tmp_buf[slot_offset], &metadata, sizeof(sec_stg_metadata_t));
    memcpy(&tmp_buf[slot_offset + sizeof(sec_stg_metadata_t)], out_data, len);

    ret = esp_tee_flash_erase_range(part_pos.offset, ALIGN_UP(SECURE_STORAGE_SIZE, FLASH_SECTOR_SIZE));
    ret |= esp_tee_flash_write(part_pos.offset, (uint32_t *)tmp_buf, SECURE_STORAGE_SIZE, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error writing encrypted data: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }
    err = ESP_OK;

exit:
    manage_other_core_state(false);
    mbedtls_gcm_free(&gcm);
    return err;
}

static esp_err_t secure_storage_read(uint16_t slot_id, uint8_t *data, size_t len, uint8_t type)
{
    esp_err_t err;

    sec_stg_metadata_t metadata;
    uint32_t slot_offset = (sizeof(sec_stg_metadata_t) + sizeof(sec_stg_key_t)) * slot_id;

    uint8_t key[AES256_GCM_KEY_BITS / 8];
    uint8_t flash_data[256] = {0};

    manage_other_core_state(true);

    int ret = esp_tee_flash_read(part_pos.offset + slot_offset, (uint32_t *)&metadata, sizeof(sec_stg_metadata_t), false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading metadata: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }

    if (metadata.data_type != type || metadata.data_len != len) {
        ESP_LOGE(TAG, "Data type/length mismatch");
        err = ESP_ERR_NOT_FOUND;
        goto exit;
    }

    ret = esp_tee_flash_read(part_pos.offset + slot_offset + sizeof(sec_stg_metadata_t), (uint32_t *)flash_data, metadata.data_len, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading data: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }

    manage_other_core_state(false);

    ESP_LOG_BUFFER_HEX_LEVEL("Encrypted data", flash_data, len, ESP_LOG_DEBUG);
    ESP_LOG_BUFFER_HEX_LEVEL("TAG data", metadata.tag, AES256_GCM_TAG_LEN, ESP_LOG_DEBUG);

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);

    err = get_sec_stg_encr_key(key, sizeof(key));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch key from eFuse!");
        goto cleanup;
    }

    ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, AES256_GCM_KEY_BITS);
    if (ret != 0) {
        err = ESP_FAIL;
        goto cleanup;
    }

    ret = mbedtls_gcm_auth_decrypt(&gcm, metadata.data_len, metadata.iv, AES256_GCM_IV_LEN,
                                   aad_buf, AES256_GCM_AAD_LEN, metadata.tag, AES256_GCM_TAG_LEN, flash_data, data);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in decrypting data: %d", ret);
        err = ESP_FAIL;
        goto cleanup;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Decrypted data", data, len, ESP_LOG_DEBUG);
    err = ESP_OK;

cleanup:
    mbedtls_gcm_free(&gcm);
exit:
    manage_other_core_state(false);
    return err;
}

/* ---------------------------------------------- Interface APIs ------------------------------------------------- */

esp_err_t esp_tee_sec_storage_init(void)
{
    ESP_LOGI(TAG, "Initializing secure storage...");
    esp_partition_info_t part_info = {};
    int ret = esp_tee_flash_find_partition(PART_TYPE_DATA, PART_SUBTYPE_DATA_TEE_SEC_STORAGE, NULL, &part_info);
    if (ret != 0) {
        ESP_LOGE(TAG, "No secure storage partition found (%d)", ret);
        return ESP_ERR_NOT_FOUND;
    } else {
        // Take backup of the partition for future usage
        part_pos = part_info.pos;
    }

    return ESP_OK;
}

static int generate_ecdsa_secp256r1_key(sec_stg_key_t *keyctx)
{
    if (keyctx == NULL) {
        return -1;
    }

    ESP_LOGI(TAG, "Generating ECDSA-SECP256R1 private key...");

    mbedtls_ecdsa_context ctxECDSA;
    mbedtls_ecdsa_init(&ctxECDSA);

    int ret = mbedtls_ecdsa_genkey(&ctxECDSA, MBEDTLS_ECP_DP_SECP256R1, rand_func, NULL);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to generate ECDSA key");
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&ctxECDSA.MBEDTLS_PRIVATE(d), keyctx->ecdsa_secp256r1.priv_key, ECDSA_SECP256R1_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X)), &keyctx->ecdsa_secp256r1.pub_key[0], ECDSA_SECP256R1_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y)), &keyctx->ecdsa_secp256r1.pub_key[ECDSA_SECP256R1_KEY_LEN], ECDSA_SECP256R1_KEY_LEN);
    if (ret != 0) {
        goto exit;
    }

    ESP_LOG_BUFFER_HEX_LEVEL("Private key", keyctx->ecdsa_secp256r1.priv_key, sizeof(keyctx->ecdsa_secp256r1.priv_key), ESP_LOG_DEBUG);

exit:
    mbedtls_ecdsa_free(&ctxECDSA);
    return ret;
}

static int generate_aes256_gcm_key(sec_stg_key_t *keyctx)
{
    if (keyctx == NULL) {
        return -1;
    }

    ESP_LOGI(TAG, "Generating AES-256-GCM key...");

    esp_fill_random(&keyctx->aes256_gcm.key, AES256_GCM_KEY_LEN);
    esp_fill_random(&keyctx->aes256_gcm.iv, AES256_GCM_IV_LEN);

    return 0;
}

esp_err_t esp_tee_sec_storage_gen_key(uint16_t slot_id, esp_tee_sec_storage_type_t key_type)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return ESP_ERR_INVALID_ARG;
    }

    if (!esp_tee_sec_storage_is_slot_empty(slot_id)) {
        ESP_LOGE(TAG, "Slot already occupied - clear before reuse");
        return ESP_ERR_INVALID_STATE;
    }

    int ret = -1;
    sec_stg_key_t keyctx;

    switch (key_type) {
        case ESP_SEC_STG_KEY_ECDSA_SECP256R1:
            if (generate_ecdsa_secp256r1_key(&keyctx) != 0) {
                ESP_LOGE(TAG, "Failed to generate ECDSA keypair (%d)", ret);
                return ESP_FAIL;
            }
            break;
        case ESP_SEC_STG_KEY_AES256:
            if (generate_aes256_gcm_key(&keyctx) != 0) {
                ESP_LOGE(TAG, "Failed to generate AES key (%d)", ret);
                return ESP_FAIL;
            }
            break;
        default:
            ESP_LOGE(TAG, "Unsupported key-type!");
            return ESP_ERR_NOT_SUPPORTED;
    }

    return secure_storage_write(slot_id, (uint8_t *)&keyctx, sizeof(keyctx), key_type);
}

esp_err_t esp_tee_sec_storage_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, esp_tee_sec_storage_sign_t *out_sign)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID || hash == NULL || out_sign == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (hlen == 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    sec_stg_key_t keyctx;

    esp_err_t err = secure_storage_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_stg_key_t), ESP_SEC_STG_KEY_ECDSA_SECP256R1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch key from slot");
        return err;
    }

    mbedtls_mpi r, s;
    mbedtls_ecp_keypair priv_key;
    mbedtls_ecdsa_context sign_ctx;

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    mbedtls_ecp_keypair_init(&priv_key);
    mbedtls_ecdsa_init(&sign_ctx);

    int ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &priv_key, keyctx.ecdsa_secp256r1.priv_key, sizeof(keyctx.ecdsa_secp256r1.priv_key));
    if (ret != 0) {
        err = ESP_FAIL;
        goto exit;
    }

    ret = mbedtls_ecdsa_from_keypair(&sign_ctx, &priv_key);
    if (ret != 0) {
        err = ESP_FAIL;
        goto exit;
    }

    ESP_LOGI(TAG, "Generating ECDSA-SECP256R1 signature...");

    ret = mbedtls_ecdsa_sign(&sign_ctx.MBEDTLS_PRIVATE(grp), &r, &s, &sign_ctx.MBEDTLS_PRIVATE(d), hash, hlen,
                             rand_func, NULL);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error generating signature: %d", ret);
        err = ESP_FAIL;
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&r, out_sign->sign_r, ECDSA_SECP256R1_KEY_LEN);
    if (ret != 0) {
        err = ESP_FAIL;
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&s, out_sign->sign_s, ECDSA_SECP256R1_KEY_LEN);
    if (ret != 0) {
        err = ESP_FAIL;
        goto exit;
    }
    err = ESP_OK;

exit:
    mbedtls_ecdsa_free(&sign_ctx);
    mbedtls_ecp_keypair_free(&priv_key);
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);

    return err;
}

esp_err_t esp_tee_sec_storage_get_pubkey(uint16_t slot_id, esp_tee_sec_storage_pubkey_t *pubkey)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID || pubkey == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    sec_stg_key_t keyctx;

    esp_err_t err = secure_storage_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_stg_key_t), ESP_SEC_STG_KEY_ECDSA_SECP256R1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch key from slot");
        return err;
    }

    memcpy(pubkey->pub_x, &keyctx.ecdsa_secp256r1.pub_key[0], ECDSA_SECP256R1_KEY_LEN);
    memcpy(pubkey->pub_y, &keyctx.ecdsa_secp256r1.pub_key[ECDSA_SECP256R1_KEY_LEN], ECDSA_SECP256R1_KEY_LEN);

    return ESP_OK;
}

bool esp_tee_sec_storage_is_slot_empty(uint16_t slot_id)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return false;
    }

    sec_stg_metadata_t metadata, blank_metadata;
    memset(&blank_metadata, 0xFF, sizeof(sec_stg_metadata_t));

    uint32_t slot_offset = (sizeof(sec_stg_metadata_t) + sizeof(sec_stg_key_t)) * slot_id;
    bool ret = false;

    manage_other_core_state(true);

    int err = esp_tee_flash_read(part_pos.offset + slot_offset, (uint32_t *)&metadata, sizeof(sec_stg_metadata_t), false);
    if (err != 0) {
        goto exit;
    }

    if (memcmp(&metadata, &blank_metadata, sizeof(sec_stg_metadata_t)) && metadata.slot_id == slot_id) {
        goto exit;
    }
    ret = true;

exit:
    manage_other_core_state(false);
    return ret;
}

esp_err_t esp_tee_sec_storage_clear_slot(uint16_t slot_id)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return ESP_ERR_INVALID_ARG;
    }

    if (esp_tee_sec_storage_is_slot_empty(slot_id)) {
        return ESP_OK;
    }

    sec_stg_key_t blank_data;
    memset(&blank_data, 0xFF, sizeof(blank_data));

    sec_stg_metadata_t blank_metadata;
    memset(&blank_metadata, 0xFF, sizeof(sec_stg_metadata_t));

    uint32_t slot_offset = (sizeof(sec_stg_metadata_t) + sizeof(sec_stg_key_t)) * slot_id;
    esp_err_t err;

    manage_other_core_state(true);

    int ret = esp_tee_flash_read(part_pos.offset, (uint32_t *)tmp_buf, SECURE_STORAGE_SIZE, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error reading flash contents: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }

    memcpy(&tmp_buf[slot_offset], &blank_metadata, sizeof(sec_stg_metadata_t));
    memcpy(&tmp_buf[slot_offset + sizeof(sec_stg_metadata_t)], &blank_data, sizeof(sec_stg_key_t));

    ret = esp_tee_flash_erase_range(part_pos.offset, ALIGN_UP(SECURE_STORAGE_SIZE, FLASH_SECTOR_SIZE));
    ret |= esp_tee_flash_write(part_pos.offset, (uint32_t *)tmp_buf, SECURE_STORAGE_SIZE, false);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error clearing slot: %d", ret);
        err = ESP_ERR_FLASH_OP_FAIL;
        goto exit;
    }
    err = ESP_OK;

exit:
    manage_other_core_state(false);
    return err;
}

static esp_err_t tee_sec_storage_crypt_common(uint16_t slot_id, uint8_t *input, uint8_t len, uint8_t *aad,
                                              uint16_t aad_len, uint8_t *tag, uint16_t tag_len, uint8_t *output,
                                              bool is_encrypt)
{
    if (slot_id > MAX_SEC_STG_SLOT_ID) {
        ESP_LOGE(TAG, "Invalid slot ID");
        return ESP_ERR_INVALID_ARG;
    }

    if (input == NULL || output == NULL || tag == NULL) {
        ESP_LOGE(TAG, "Invalid input/output/tag buffer");
        return ESP_ERR_INVALID_ARG;
    }

    if (len == 0 || tag_len == 0) {
        ESP_LOGE(TAG, "Invalid length/tag length");
        return ESP_ERR_INVALID_SIZE;
    }

    sec_stg_key_t keyctx;
    esp_err_t err = secure_storage_read(slot_id, (uint8_t *)&keyctx, sizeof(keyctx), 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch key from slot");
        return err;
    }

    mbedtls_gcm_context gcm;
    mbedtls_gcm_init(&gcm);

    int ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, keyctx.aes256_gcm.key, AES256_GCM_KEY_BITS);
    if (ret != 0) {
        ESP_LOGE(TAG, "Error in setting key: %d", ret);
        err = ESP_FAIL;
        goto exit;
    }

    if (is_encrypt) {
        ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, keyctx.aes256_gcm.iv, AES256_GCM_IV_LEN,
                                        aad, aad_len, input, output, tag_len, tag);
        if (ret != 0) {
            ESP_LOGE(TAG, "Error in encrypting data: %d", ret);
            err = ESP_FAIL;
        }
    } else {
        ret = mbedtls_gcm_auth_decrypt(&gcm, len, keyctx.aes256_gcm.iv, AES256_GCM_IV_LEN,
                                       aad, aad_len, tag, tag_len, input, output);
        if (ret != 0) {
            ESP_LOGE(TAG, "Error in decrypting data: %d", ret);
            err = ESP_FAIL;
        }
    }
    err = ESP_OK;

exit:
    mbedtls_gcm_free(&gcm);
    return err;
}

esp_err_t esp_tee_sec_storage_encrypt(uint16_t slot_id, uint8_t *input, uint8_t len, uint8_t *aad,
                                      uint16_t aad_len, uint8_t *tag, uint16_t tag_len, uint8_t *output)
{
    return tee_sec_storage_crypt_common(slot_id, input, len, aad, aad_len, tag, tag_len, output, true);
}

esp_err_t esp_tee_sec_storage_decrypt(uint16_t slot_id, uint8_t *input, uint8_t len, uint8_t *aad,
                                      uint16_t aad_len, uint8_t *tag, uint16_t tag_len, uint8_t *output)
{
    return tee_sec_storage_crypt_common(slot_id, input, len, aad, aad_len, tag, tag_len, output, false);
}
