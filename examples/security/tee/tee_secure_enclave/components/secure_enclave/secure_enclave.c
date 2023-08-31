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
#include "esp_rom_spiflash.h"
#include "esp_efuse.h"
#include "soc/efuse_reg.h"

#include "esp_secure_enclave.h"
#include "secure_service_num.h"
#include "esp_rom_sys.h"
#include "permc_ll.h"

#define _DEBUG                              0
#define SECURE_ENCLAVE_OFFSET               0x30000             // Hardcoded. This should match with partition table entries
#define SECURE_ENCLAVE_SIZE                 2048
#define GCM_KEY_SIZE_BITS                   256

#define SCRATCH_OFFSET                      0x31000             // Hardcoded. This should match with partition table entries

// Optimal IV length
#define IV_LEN                              12
// Optimal TAG length
#define TAG_LEN                             16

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
    uint8_t pub_key[2*MAX_ECDSA_SUPPORTED_KEY_LEN];
} __attribute__((aligned(4))) __attribute__((__packed__)) sec_enc_key_t;

_Static_assert(sizeof(sec_enc_metadata_t) == 36, "Incorrect sec_enc_metadata_t size");
_Static_assert(sizeof(sec_enc_key_t) == 100, "Incorrect sec_enc_key_t size");

// Need this buffer to read the flash data and then modify and write it back
// esp_rom_spiflash_write requires that we erase the region before writing to it
// TODO: IDF-7586
static uint8_t tmp_buf[SECURE_ENCLAVE_SIZE];

static uint8_t key[GCM_KEY_SIZE_BITS / 8];

static uint8_t out_data[256];
static uint8_t add_buf[16];
static uint16_t add_buf_len = 16;

static uint8_t flash_data[256];

extern int esp_fill_random(void *buf, size_t len);
extern void spi_common_set_dummy_output(esp_rom_spiflash_read_mode_t mode);
extern void spi_dummy_len_fix(uint8_t spi, uint8_t freqdiv);

/* This function should be called before calling esp_rom flash APIs.
 * It configures the flash parameters correctly as required by the ROM flash APIs
 */
static void fix_rom_func(void)
{
    uint32_t freqdiv = 0;

#if CONFIG_ESPTOOLPY_FLASHFREQ_80M && !CONFIG_ESPTOOLPY_OCT_FLASH
    freqdiv = 1;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_80M && CONFIG_ESPTOOLPY_OCT_FLASH
    freqdiv = 2;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_40M
    freqdiv = 2;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_26M
    freqdiv = 3;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_20M
    freqdiv = 4;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_120M
    freqdiv = 2;
#endif

#if CONFIG_IDF_TARGET_ESP32
    uint32_t dummy_bit = 0;
#if CONFIG_ESPTOOLPY_FLASHFREQ_80M
    dummy_bit = ESP_ROM_SPIFLASH_DUMMY_LEN_PLUS_80M;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_40M
    dummy_bit = ESP_ROM_SPIFLASH_DUMMY_LEN_PLUS_40M;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_26M
    dummy_bit = ESP_ROM_SPIFLASH_DUMMY_LEN_PLUS_26M;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_20M
    dummy_bit = ESP_ROM_SPIFLASH_DUMMY_LEN_PLUS_20M;
#endif
    g_rom_spiflash_dummy_len_plus[1] = dummy_bit;
#else
    spi_dummy_len_fix(1, freqdiv);
#endif//CONFIG_IDF_TARGET_ESP32

    esp_rom_spiflash_read_mode_t read_mode;
#if CONFIG_ESPTOOLPY_FLASHMODE_QIO
    read_mode = ESP_ROM_SPIFLASH_QIO_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_QOUT
    read_mode = ESP_ROM_SPIFLASH_QOUT_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_DIO
    read_mode = ESP_ROM_SPIFLASH_DIO_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_DOUT
    read_mode = ESP_ROM_SPIFLASH_DOUT_MODE;
#elif CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_STR
    read_mode = ESP_ROM_SPIFLASH_OPI_STR_MODE;
#elif CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_DTR
    read_mode = ESP_ROM_SPIFLASH_OPI_DTR_MODE;
#endif

#if !CONFIG_IDF_TARGET_ESP32S2 && !CONFIG_IDF_TARGET_ESP32
    spi_common_set_dummy_output(read_mode);
#endif //!CONFIG_IDF_TARGET_ESP32S2
    esp_rom_spiflash_config_clk(freqdiv, 1);
#if !CONFIG_ESPTOOLPY_OCT_FLASH
    esp_rom_spiflash_config_readmode(read_mode);
#endif
}

static void _get_aes_gcm_key(uint8_t *key_buf)
{
    uint32_t *key = (uint32_t *)key_buf;
    for (int i = 0; i < 8; i++) {
        // Using BLOCK2 because it contains data (calibration data) and not all zeros like other KEY blocks
        key[i] =(*(volatile uint32_t *)(EFUSE_RD_SYS_PART1_DATA0_REG + i * 4));
    }
}

static int _secure_enclave_write(uint16_t slot_id, uint8_t *data, size_t len)
{
    int ret;
    uint8_t iv[IV_LEN];
    uint8_t tag[TAG_LEN];
    mbedtls_gcm_context gcm;

    mbedtls_gcm_init( &gcm );

    _get_aes_gcm_key(key);

    ret = mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, GCM_KEY_SIZE_BITS);

    if (ret != 0) {
        esp_rom_printf("Error in setting key: %d\n", ret);
    }

    // Generate different IV everytime GCM encrypt is called
    esp_fill_random(iv, IV_LEN);

    ret = mbedtls_gcm_crypt_and_tag(&gcm, MBEDTLS_GCM_ENCRYPT, len, iv, IV_LEN,
                              add_buf, add_buf_len, data, out_data, TAG_LEN, tag);
    if (ret != 0) {
        esp_rom_printf("Error in encrypting data: %d\n", ret);
    }

#if _DEBUG
    esp_rom_printf("Encrypted data:\n");
    for(int i = 0; i < len; i++) {
        esp_rom_printf("0x%02x ", out_data[i]);
    }
    esp_rom_printf("\n\n");

    esp_rom_printf("TAG data:\n");
    for(int i = 0; i < 16; i++) {
        esp_rom_printf("0x%02x ", tag[i]);
    }
    esp_rom_printf("\n\n");
#endif

    // Currently keeping the owner ID as 0
    sec_enc_metadata_t metadata;
    metadata.owner_id = 0;
    metadata.slot_id = slot_id;
    memcpy(metadata.iv, iv, IV_LEN);
    memcpy(metadata.tag, tag, TAG_LEN);
    metadata.data_len = len;

    uint32_t slot_offset = (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t)) * slot_id;

    fix_rom_func();

    uint32_t other_core = esp_cpu_get_core_id() ? 0 : 1;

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
    esp_cpu_stall(other_core);

    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_ALL);

    /* XXX: esp_rom_spiflash_read API reads all 0xFFs if esp_rom_spiflash_write is not called before.
     *      So calling esp_rom_spiflash_write on a scratch partition to ensure that read API reads correct
     *      data
     */
    ret = esp_rom_spiflash_write(SCRATCH_OFFSET, (uint32_t *)tmp_buf, 0x100);
    if (ret != ESP_OK) {
        esp_rom_printf("Error writing to scratch partition: %d\n", ret);
        goto exit;
    }

    /* ROM flash APIs require the region to be erased before writing to it.
     * For that, we read the entire sector, make changes in read buffer, and then write
     * the entire data back in flash.
     *
     * This opens up a small window when the sector has been erased but the device resets before writing the
     * data back in flash. This can lead to loss of data.
     *
     * TODO: IDF-7586
     */
    ret = esp_rom_spiflash_read(SECURE_ENCLAVE_OFFSET, (uint32_t *)tmp_buf, SECURE_ENCLAVE_SIZE);
    if (ret != ESP_OK) {
        esp_rom_printf("Error reading flash contents: %d\n", ret);
        goto exit;
    }

    memcpy(&tmp_buf[slot_offset], &metadata, sizeof(sec_enc_metadata_t));
    memcpy(&tmp_buf[slot_offset + sizeof(sec_enc_metadata_t)], out_data, len);

    esp_rom_spiflash_erase_area(SECURE_ENCLAVE_OFFSET, SECURE_ENCLAVE_SIZE);

    ret = esp_rom_spiflash_write(SECURE_ENCLAVE_OFFSET, (uint32_t *)tmp_buf, SECURE_ENCLAVE_SIZE);
    if (ret != ESP_OK) {
        esp_rom_printf("Error writing encrypted data: %d\n", ret);
        goto exit;
    }

    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_NONE);

exit:
    esp_cpu_unstall(other_core);
    return ret;
}

static int _secure_enclave_read(uint16_t slot_id, uint8_t *data, size_t len)
{
    int ret;
    sec_enc_metadata_t metadata;

    fix_rom_func();

    uint32_t other_core = esp_cpu_get_core_id() ? 0 : 1;

    uint32_t slot_offset = (sizeof(sec_enc_metadata_t) + sizeof(sec_enc_key_t)) * slot_id;

    /* In dual core scenarios, the other core might be executing from flash through cache
     * while this core tries to write to flash, this can raise an exception.
     * Ideally, we should disable cache and block tasks running on the other core (like how its
     * handled in spi_flash) but since TEE doesn't have any knowledge of OS and IPC task we can't do that.
     * Instead, we are halting the other core. This will cause time drift on other CPU
     *
     * This read from flash routine takes around 2-4us
     *
     * TODO: IDF-7587
     */
    esp_cpu_stall(other_core);

    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_ALL);

    /* XXX: esp_rom_spiflash_read API reads all 0xFFs if esp_rom_spiflash_write is not called before.
     *      So calling esp_rom_spiflash_write on a scratch partition to ensure that read API reads correct
     *      data
     */
    ret = esp_rom_spiflash_write(SCRATCH_OFFSET, (uint32_t *)tmp_buf, 0x100);
    if (ret != ESP_OK) {
        esp_rom_printf("Error writing to scratch partition: %d\n", ret);
        goto cleanup;
    }

    ret = esp_rom_spiflash_read(SECURE_ENCLAVE_OFFSET + slot_offset, (uint32_t *)&metadata, sizeof(sec_enc_metadata_t));
    if (ret != ESP_OK) {
        esp_rom_printf("Error reading metadata: %d\n", ret);
        goto cleanup;
    }

    if (len != metadata.data_len) {
        esp_rom_printf("Incorrect length: %d (expected %d)\n", len, metadata.data_len);
        goto cleanup;
    }

    ret = esp_rom_spiflash_read(SECURE_ENCLAVE_OFFSET + slot_offset + sizeof(sec_enc_metadata_t), (uint32_t *)flash_data, metadata.data_len);
    if (ret != ESP_OK) {
        esp_rom_printf("Error reading data: %d\n", ret);
    }

    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_NONE);

cleanup:
    esp_cpu_unstall(other_core);
    if (ret != ESP_OK) {
        return -1;
    }

#if _DEBUG
    esp_rom_printf("[R] Encrypted data:\n");
    for(int i = 0; i < len; i++) {
        esp_rom_printf("0x%02x ", flash_data[i]);
    }
    esp_rom_printf("\n\n");

    esp_rom_printf("[R] TAG data:\n");
    for(int i = 0; i < 16; i++) {
        esp_rom_printf("0x%02x ", metadata.tag[i]);
    }
    esp_rom_printf("\n\n");
#endif

    mbedtls_gcm_context gcm;

    mbedtls_gcm_init( &gcm );

    _get_aes_gcm_key(key);

    mbedtls_gcm_setkey(&gcm, MBEDTLS_CIPHER_ID_AES, key, GCM_KEY_SIZE_BITS);

    ret = mbedtls_gcm_auth_decrypt(&gcm, metadata.data_len, metadata.iv, IV_LEN,
            add_buf, add_buf_len, metadata.tag, TAG_LEN, flash_data, data);

    if (ret != 0) {
        esp_rom_printf("Error in decrypting data: %d\n", ret);
        return ret;
    }

#if _DEBUG
    esp_rom_printf("Decrypted data:\n");
    for(int i = 0; i < len; i++) {
        esp_rom_printf("0x%02x ", data[i]);
    }
    esp_rom_printf("\n\n");
#endif
    return ret;
}

void _ss_esp_secure_enclave_init(void)
{
    /* Currently, no checks done here.
     * Ideally we should check for "secure_enclave" partition in partition table and do some integrity check
     */
   esp_rom_printf("[+] Initialize secure enclave\n");
}

static int rand_func(void *rng_state, unsigned char *output, size_t len)
{
    esp_fill_random(output, len);
    return 0;
}

int _ss_esp_secure_enclave_gen_key(uint16_t slot_id)
{
    sec_enc_key_t keyctx = {0};

    if (slot_id > MAX_SLOT_ID) {
        esp_rom_printf("[-] Invalid slot ID\n");
        return -1;
    }

    esp_rom_printf("[+] Generating ECDSA 256 private key\n");

    mbedtls_ecdsa_context ctxECDSA;

    mbedtls_ecdsa_init(&ctxECDSA);

    mbedtls_ecdsa_genkey(&ctxECDSA, MBEDTLS_ECP_DP_SECP256R1,
            rand_func, NULL);

    mbedtls_mpi_write_binary(&ctxECDSA.MBEDTLS_PRIVATE(d), keyctx.priv_key, MAX_ECDSA_SUPPORTED_KEY_LEN);

    mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X)), &keyctx.pub_key[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    mbedtls_mpi_write_binary(&(ctxECDSA.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y)), &keyctx.pub_key[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);

    keyctx.curve = 0;

#if _DEBUG
    esp_rom_printf("Priv key:\n");
    for(int i = 0; i < 32; i++) {
        esp_rom_printf("0x%02x ", keyctx.priv_key[i]);
    }
    esp_rom_printf("\n\n");
#endif

    return _secure_enclave_write(slot_id, (uint8_t *)&keyctx, sizeof(keyctx));
}

int _ss_esp_secure_enclave_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, uint8_t *out_sign, size_t buf_len)
{
    sec_enc_key_t keyctx;
    mbedtls_ecp_keypair priv_key;
    mbedtls_mpi r, s;

    if (slot_id > MAX_SLOT_ID) {
        esp_rom_printf("[-] Invalid slot ID\n");
        return -1;
    }

    if (buf_len <  2 * MAX_ECDSA_SUPPORTED_KEY_LEN) {
        esp_rom_printf("[-] Insufficient data buffer length\n");
        return -1;
    }

    int ret = _secure_enclave_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_enc_key_t));

    if (ret != 0) {
        esp_rom_printf("[-] Invalid key\n");
    }

    mbedtls_ecp_keypair_init(&priv_key);

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &priv_key, keyctx.priv_key, 32);

    mbedtls_ecdsa_context sign_ctx;
    mbedtls_ecdsa_init(&sign_ctx);
    mbedtls_ecdsa_from_keypair(&sign_ctx, &priv_key);

    esp_rom_printf("[+] Generating ECDSA 256 signature\n");

    ret = mbedtls_ecdsa_sign(&sign_ctx.MBEDTLS_PRIVATE(grp), &r, &s, &sign_ctx.MBEDTLS_PRIVATE(d), hash, hlen,
                            rand_func, NULL);

    if (ret != 0) {
        esp_rom_printf("[-] Error generating signature :%d\n", ret);
        return ret;
    }

    mbedtls_mpi_write_binary(&r, &out_sign[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    mbedtls_mpi_write_binary(&s, &out_sign[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);

    return ret;
}

int _ss_esp_secure_enclave_get_pubkey(uint16_t slot_id, sec_enc_pubkey_t *pubkey)
{
    sec_enc_key_t keyctx;

    if (slot_id > MAX_SLOT_ID) {
        esp_rom_printf("[-] Invalid slot ID\n");
        return -1;
    }

    int ret = _secure_enclave_read(slot_id, (uint8_t *)&keyctx, sizeof(sec_enc_key_t));

    if (ret != 0) {
        esp_rom_printf("[-] Invalid key\n");
        return -1;
    }

    memcpy(pubkey->pub_x, &keyctx.pub_key[0], MAX_ECDSA_SUPPORTED_KEY_LEN);
    memcpy(pubkey->pub_y, &keyctx.pub_key[MAX_ECDSA_SUPPORTED_KEY_LEN], MAX_ECDSA_SUPPORTED_KEY_LEN);

    return 0;
}
