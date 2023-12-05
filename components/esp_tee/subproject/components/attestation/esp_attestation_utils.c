/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <inttypes.h>

#include <sys/param.h>
#include <sys/queue.h>

#include "esp_log.h"
#include "esp_err.h"
#include "hal/efuse_hal.h"

#include "esp_app_format.h"
#include "esp_image_format.h"
#include "esp_app_desc.h"

#if ESP_TEE_BUILD
#include "esp_flash_partitions.h"
#include "bootloader_sha.h"
#include "bootloader_utility_tee.h"
#include "esp_tee_flash.h"
#include "esp_secure_enclave.h"
#else
#include "bootloader_flash_priv.h"
#include "mbedtls/sha256.h"
#include "esp_partition.h"
#include "esp_ota_ops.h"
#endif

#include "esp_random.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"
#include "mbedtls/pk.h"

#include "json_generator.h"
#include "esp_attestation_utils.h"

#define DIGEST_HEXSTR_LEN            (MAX_DIGEST_SZ * 2 + 1)
#define ESP_ATT_CLAIM_JSON_MAX_SIZE  (384)
#define ESP_ATT_HDR_JSON_MAX_SIZE    (128)

#if ESP_TEE_BUILD
#define ESP_ATT_TK_KEY_ID  (CONFIG_SECURE_TEE_ATT_KEY_SLOT_ID)
#else
#define ESP_ATT_TK_KEY_ID  (-1)
#endif

static const char *TAG = "esp_att_utils";

/* Forward declaration */
static esp_err_t read_partition(uint32_t offset, void *buf, size_t size);
static esp_err_t get_flash_contents_sha256(uint32_t flash_offset, uint32_t len, uint8_t *digest);
static esp_err_t get_active_app_part_pos(esp_partition_pos_t *pos);
static esp_err_t get_active_tee_part_pos(esp_partition_pos_t *pos);

static esp_err_t gen_ecdsa_keypair_secp256r1(esp_att_ecdsa_keypair_t *keypair);
static esp_err_t get_ecdsa_sign_secp256r1(esp_att_ecdsa_keypair_t *keypair, uint8_t *digest, size_t len,
                                          uint8_t *sign_r, size_t sign_r_len, uint8_t *sign_s, size_t sign_s_len);

/* ---------------------------------------------- Helper APIs ------------------------------------------------- */

static size_t digest_type_to_len(esp_att_part_digest_type_t digest)
{
    size_t digest_len = 0;

    switch(digest) {
        case ESP_ATT_DIGEST_TYPE_SHA256:
            digest_len = SHA256_DIGEST_SZ;
            break;
        default:
            break;
    }

    return digest_len;
}

static int hexbuf_to_hexstr(const void *hexbuf, size_t hexbuf_sz, char *hexstr, size_t hexstr_len)
{
    if (hexbuf == NULL || hexstr == NULL || hexbuf_sz == 0 || hexstr_len < (hexbuf_sz * 2 + 1)) {
        return -1;
    }
    memset(hexstr, 0x00, hexstr_len);

    const uint8_t *bytes = (const uint8_t *)hexbuf;

    for (size_t i = 0; i < hexbuf_sz; i++) {
        for (int shift = 0; shift < 2; shift++) {
            uint8_t nibble = (bytes[i] >> (shift ? 0 : 4)) & 0x0F;
            if (nibble < 10) {
                hexstr[i * 2 + shift] = '0' + nibble;
            } else {
                hexstr[i * 2 + shift] = 'a' + nibble - 10;
            }
        }
    }
    return 0;
}

#if ESP_TEE_BUILD

static esp_err_t read_partition(uint32_t offset, void *buf, size_t size)
{
    return (esp_err_t)esp_tee_flash_read(offset, buf, size, true);
}

static esp_err_t get_flash_contents_sha256(uint32_t flash_offset, uint32_t len, uint8_t *digest)
{
    if (digest == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t mmu_free_pages_count = esp_tee_flash_mmap_get_free_pages();
    uint32_t partial_image_len = mmu_free_pages_count * CONFIG_MMU_PAGE_SIZE;

    bootloader_sha256_handle_t sha_handle = NULL;
    sha_handle = bootloader_sha256_start();
    if (sha_handle == NULL) {
        return ESP_ERR_NO_MEM;
    }

    while (len > 0) {
        uint32_t mmap_len = MIN(len, partial_image_len);
        const void * image = esp_tee_flash_mmap(flash_offset, mmap_len);
        if (image == NULL) {
            bootloader_sha256_finish(sha_handle, NULL);
            return ESP_FAIL;
        }
        bootloader_sha256_data(sha_handle, image, mmap_len);
        esp_tee_flash_munmap(image);

        flash_offset += mmap_len;
        len -= mmap_len;
    }

    bootloader_sha256_finish(sha_handle, digest);
    return ESP_OK;
}

static esp_err_t get_active_app_part_pos(esp_partition_pos_t *pos)
{
    if (pos == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_partition_info_t *running_app = esp_tee_flash_get_running_ns_partition();
    if (running_app->magic != ESP_PARTITION_MAGIC) {
        return ESP_ERR_NOT_FOUND;
    }

    memcpy(pos, &running_app->pos, sizeof(esp_partition_pos_t));
    return ESP_OK;
}

static esp_err_t get_active_tee_part_pos(esp_partition_pos_t *pos)
{
    /* HACK: For testing purposes, we currently don't have a TEE OTA data partition */
    uint8_t tee_active_part = bootloader_utility_tee_get_boot_partition(NULL);
    if (tee_active_part > PART_SUBTYPE_TEE_1) {
        return ESP_ERR_NOT_FOUND;
    }

    esp_partition_info_t part_info = {};
    int ret = esp_tee_flash_find_partition(PART_TYPE_TEE, tee_active_part, NULL, &part_info);
    if (ret != 0) {
        return ESP_ERR_NOT_FOUND;
    }

    memcpy(pos, &part_info.pos, sizeof(esp_partition_pos_t));
    return ESP_OK;
}

static bool check_if_keypair_exists(uint16_t slot_id)
{
    sec_enc_pubkey_t pubkey = {0};

    int ret = esp_secure_enclave_get_pubkey(ESP_ATT_TK_KEY_ID, &pubkey);
    if (ret != 0) {
        return false;
    }

    return true;
}

static esp_err_t gen_ecdsa_keypair_secp256r1(esp_att_ecdsa_keypair_t *keypair)
{
    if (keypair == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = ESP_FAIL;
    int ret = -1;

    memset(keypair, 0x00, sizeof(esp_att_ecdsa_keypair_t));

    uint16_t slot_id = ESP_ATT_TK_KEY_ID;
    sec_enc_pubkey_t pubkey = {0};

    esp_secure_enclave_init();

    if (!check_if_keypair_exists(slot_id)) {
        ret = esp_secure_enclave_gen_key(slot_id);
        if (ret != 0) {
            goto exit;
        }
    }

    ret = esp_secure_enclave_get_pubkey(slot_id, &pubkey);
    if (ret != 0) {
        goto exit;
    }

    memcpy(keypair->pub_key_x, pubkey.pub_x, sizeof(pubkey.pub_x));
    memcpy(keypair->pub_key_y, pubkey.pub_y, sizeof(pubkey.pub_y));

    err = ESP_OK;
exit:
    return err;
}

static esp_err_t get_ecdsa_sign_secp256r1(esp_att_ecdsa_keypair_t *keypair, uint8_t *digest, size_t len,
                                          uint8_t *sign_r, size_t sign_r_len, uint8_t *sign_s, size_t sign_s_len)
{
    if (sign_r == NULL || sign_s == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (sign_r_len == 0 || sign_s_len == 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    uint8_t sign[SECP256R1_ECDSA_SIG_LEN + 1] = {0};
    int ret = esp_secure_enclave_get_signature(ESP_ATT_TK_KEY_ID, digest, len, sign, sizeof(sign));
    if (ret != 0) {
        return ESP_FAIL;
    }

    memcpy(sign_r, &sign[0], sign_r_len);
    memcpy(sign_s, &sign[0] + sign_r_len, sign_s_len);

    return ESP_OK;
}

#else

static int rng_func(void *rng_ctx, unsigned char *output, size_t len)
{
    esp_fill_random(output, len);
    return 0;
}

static esp_err_t read_partition(uint32_t offset, void *buf, size_t size)
{
    return esp_flash_read(NULL, buf, offset, size);
}

static esp_err_t get_flash_contents_sha256(uint32_t flash_offset, uint32_t len, uint8_t *digest)
{
    if (digest == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err =  ESP_FAIL;

    uint32_t mmu_free_pages_count = bootloader_mmap_get_free_pages();
    uint32_t partial_image_len = mmu_free_pages_count * CONFIG_MMU_PAGE_SIZE;

    mbedtls_sha256_context sha256_ctx;
    mbedtls_sha256_init(&sha256_ctx);

    if (mbedtls_sha256_starts(&sha256_ctx, false) != 0) {
        goto exit;
    }

    while (len > 0) {
        uint32_t mmap_len = MIN(len, partial_image_len);
        const void *image = bootloader_mmap(flash_offset, mmap_len);
        if (image == NULL) {
            goto exit;
        }
        if (mbedtls_sha256_update(&sha256_ctx, image, mmap_len) != 0) {
            goto exit;
        }
        bootloader_munmap(image);

        flash_offset += mmap_len;
        len -= mmap_len;
    }

    if (mbedtls_sha256_finish(&sha256_ctx, digest) != 0) {
        goto exit;
    }

    err = ESP_OK;
exit:
    mbedtls_sha256_free(&sha256_ctx);
    return err;
}

static esp_err_t get_active_app_part_pos(esp_partition_pos_t *pos)
{
    if (pos == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const esp_partition_t *running_part = esp_ota_get_running_partition();
    if (running_part == NULL) {
        return ESP_ERR_NOT_FOUND;
    }

    pos->offset = running_part->address;
    pos->size = running_part->size;

    return ESP_OK;
}

static esp_err_t get_active_tee_part_pos(esp_partition_pos_t *pos)
{
    return ESP_ERR_NOT_SUPPORTED;
}

static esp_err_t gen_ecdsa_keypair_secp256r1(esp_att_ecdsa_keypair_t *keypair)
{
    if (keypair == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(keypair, 0x00, sizeof(esp_att_ecdsa_keypair_t));

    int ret = -1;
    esp_err_t err = ESP_FAIL;

    mbedtls_ecdsa_context ecdsa_ctx;
    mbedtls_ecdsa_init(&ecdsa_ctx);

    ret = mbedtls_ecdsa_genkey(&ecdsa_ctx, MBEDTLS_ECP_DP_SECP256R1, rng_func, NULL);
    if (ret != 0) {
        goto exit;
    }

    size_t pvt_len = mbedtls_mpi_size(&ecdsa_ctx.MBEDTLS_PRIVATE(d));
    ret = mbedtls_mpi_write_binary(&ecdsa_ctx.MBEDTLS_PRIVATE(d), (unsigned char *)keypair->pvt_key, pvt_len);
    if (ret != 0) {
        goto exit;
    }

    size_t pubx_len = mbedtls_mpi_size(&(ecdsa_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X)));
    ret = mbedtls_mpi_write_binary(&(ecdsa_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X)), (unsigned char *)(keypair->pub_key_x), pubx_len);
    if (ret != 0) {
        goto exit;
    }

    size_t puby_len = mbedtls_mpi_size(&(ecdsa_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y)));
    ret = mbedtls_mpi_write_binary(&(ecdsa_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y)), (unsigned char *)(keypair->pub_key_y), puby_len);
    if (ret != 0) {
        goto exit;
    }

    keypair->curve = 0;
    err = ESP_OK;

exit:
    mbedtls_ecdsa_free(&ecdsa_ctx);
    return err;
}

static esp_err_t get_ecdsa_sign_secp256r1(esp_att_ecdsa_keypair_t *keypair, uint8_t *digest, size_t len,
                                          uint8_t *sign_r, size_t sign_r_len, uint8_t *sign_s, size_t sign_s_len)
{
    if (sign_r == NULL || sign_s == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (sign_r_len == 0 || sign_s_len == 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t err = ESP_FAIL;

    mbedtls_ecp_keypair pvt_key;
    mbedtls_mpi r, s;

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    mbedtls_ecp_keypair_init(&pvt_key);

    int ret = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &pvt_key, keypair->pvt_key, sizeof(keypair->pvt_key));
    if (ret != 0) {
        goto exit;
    }

    mbedtls_ecdsa_context ecdsa_ctx;
    mbedtls_ecdsa_init(&ecdsa_ctx);

    ret = mbedtls_ecdsa_from_keypair(&ecdsa_ctx, &pvt_key);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_ecdsa_sign(&ecdsa_ctx.MBEDTLS_PRIVATE(grp), &r, &s, &ecdsa_ctx.MBEDTLS_PRIVATE(d),
                             digest, len, rng_func, NULL);
    if (ret != 0) {
        return ret;
    }

    size_t r_len = mbedtls_mpi_size(&r);
    if (r_len > sign_s_len) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&r, (unsigned char *)(sign_r), r_len);
    if (ret != 0) {
        goto exit;
    }

    size_t s_len = mbedtls_mpi_size(&s);
    if (s_len > sign_s_len) {
        goto exit;
    }

    ret = mbedtls_mpi_write_binary(&s, (unsigned char *)(sign_s), s_len);
    if (ret != 0) {
        goto exit;
    }

    err = ESP_OK;

exit:
    mbedtls_ecdsa_free(&ecdsa_ctx);
    mbedtls_ecp_keypair_free(&pvt_key);
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);

    return err;
}

#endif

esp_err_t esp_att_utils_get_active_part_pos(esp_att_part_type_t part_type, esp_partition_pos_t *active_pos)
{
    if (active_pos == NULL || part_type > ESP_ATT_PART_TYPE_APP) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err;
    esp_partition_pos_t pos = {};

    switch (part_type) {
        case ESP_ATT_PART_TYPE_BOOTLOADER:
            pos.offset = CONFIG_BOOTLOADER_OFFSET_IN_FLASH;
            pos.size = CONFIG_PARTITION_TABLE_OFFSET - CONFIG_BOOTLOADER_OFFSET_IN_FLASH;
            break;
        case ESP_ATT_PART_TYPE_APP:
            err = get_active_app_part_pos(&pos);
            if (err != ESP_OK) {
                return err;
            }
            break;
        case ESP_ATT_PART_TYPE_TEE:
            err = get_active_tee_part_pos(&pos);
            if (err != ESP_OK) {
                return err;
            }
            break;
        default:
            ESP_LOGE(TAG, "Unsupported partition type!");
            return ESP_ERR_NOT_FOUND;
    }

    memcpy(active_pos, &pos, sizeof(esp_partition_pos_t));
    return ESP_OK;
}

esp_err_t esp_att_utils_get_part_digest(const esp_partition_pos_t *pos, esp_att_part_digest_info_t *part_digest)
{
    if (pos == NULL || part_digest == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_image_metadata_t metadata = {};
    esp_err_t err = esp_image_get_metadata(pos, &metadata);
    if (err != ESP_OK) {
        return err;
    }

    memset(part_digest, 0x00, sizeof(esp_att_part_digest_info_t));

    part_digest->type = ESP_ATT_DIGEST_TYPE_SHA256;
    size_t digest_len = digest_type_to_len(part_digest->type);
    size_t image_len = metadata.image_len - digest_len;

    uint8_t *digest = calloc(digest_len, sizeof(uint8_t));
    if (digest == NULL) {
        return ESP_ERR_NO_MEM;
    }

    err = get_flash_contents_sha256(pos->offset, image_len, digest);
    if (err != ESP_OK) {
        return err;
    }

    if (memcmp(digest, &metadata.image_digest, digest_len)) {
        part_digest->digest_validated = false;
    } else {
        part_digest->digest_validated = true;
    }
    part_digest->sign_verified = false;

    memset(part_digest->calc_digest, 0x00, sizeof(part_digest->calc_digest));
    memcpy(part_digest->calc_digest, digest, digest_len);
    free(digest);

    return ESP_OK;
}

esp_err_t esp_att_utils_get_part_app_desc(const esp_partition_pos_t *pos, esp_app_desc_t *app_desc)
{
    if (pos == NULL || app_desc == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint32_t app_desc_offset = pos->offset + sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);
    esp_err_t err = read_partition(app_desc_offset, app_desc, sizeof(esp_app_desc_t));
    if (err != ESP_OK) {
        return err;
    }

    if (app_desc->magic_word != ESP_APP_DESC_MAGIC_WORD) {
        return ESP_ERR_NOT_FOUND;
    }

    return ESP_OK;
}

esp_err_t esp_att_utils_get_part_chip_rev(const esp_partition_pos_t *pos, esp_att_part_chip_rev_t *chip_rev)
{
    if (pos == NULL || chip_rev == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_image_header_t img_hdr = {};
    esp_err_t err = read_partition(pos->offset, &img_hdr, sizeof(esp_image_header_t));
    if (err != ESP_OK) {
        return err;
    }

    if (img_hdr.magic != ESP_IMAGE_HEADER_MAGIC) {
        return ESP_ERR_NOT_FOUND;
    }

    chip_rev->min_chip_rev = img_hdr.min_chip_rev_full;
    chip_rev->max_chip_rev = img_hdr.max_chip_rev_full;

    return ESP_OK;
}

esp_err_t esp_att_utils_get_btl_claim_data(esp_att_part_metadata_t *btl_metadata)
{
    esp_partition_pos_t btl_pos = {};
    esp_err_t err = esp_att_utils_get_active_part_pos(ESP_ATT_PART_TYPE_BOOTLOADER, &btl_pos);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get running app partition!");
        return err;
    }

    esp_att_part_digest_info_t btl_digest = {};
    err = esp_att_utils_get_part_digest(&btl_pos, &btl_digest);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get bootloader image digest!");
        return err;
    }

    esp_att_part_chip_rev_t btl_chip_rev = {};
    err = esp_att_utils_get_part_chip_rev(&btl_pos, &btl_chip_rev);
        if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get bootloader image chip rev!");
        return err;
    }

    /* Clearing and populating the bootloader FW metadata */
    memset(btl_metadata, 0x00, sizeof(esp_att_part_metadata_t));

    btl_metadata->type = ESP_ATT_PART_TYPE_BOOTLOADER;
    btl_metadata->secure_ver = UINT32_MAX;

    char btl_ver[32] = {0};
    char btl_idf_ver[32] = {0};

    memcpy(btl_metadata->ver, btl_ver, sizeof(btl_metadata->ver));
    memcpy(btl_metadata->idf_ver, btl_idf_ver, sizeof(btl_metadata->idf_ver));

    memcpy(&btl_metadata->part_digest, &btl_digest, sizeof(esp_att_part_digest_info_t));
    memcpy(&btl_metadata->part_chip_rev, &btl_chip_rev, sizeof(esp_att_part_chip_rev_t));

    return ESP_OK;
}

esp_err_t esp_att_utils_get_app_claim_data(esp_att_part_metadata_t *app_metadata)
{
    esp_partition_pos_t app_pos = {};
    esp_err_t err = esp_att_utils_get_active_part_pos(ESP_ATT_PART_TYPE_APP, &app_pos);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get running app partition!");
        return err;
    }

    esp_att_part_digest_info_t app_digest = {};
    err = esp_att_utils_get_part_digest(&app_pos, &app_digest);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get app image digest!");
        return err;
    }

    esp_app_desc_t ns_app_desc = {};
    err = esp_att_utils_get_part_app_desc(&app_pos, &ns_app_desc);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get app partition description!");
        return err;
    }

    esp_att_part_chip_rev_t app_chip_rev = {};
    err = esp_att_utils_get_part_chip_rev(&app_pos, &app_chip_rev);
        if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get app image chip rev!");
        return err;
    }

    /* Clearing and populating the bootloader FW metadata */
    memset(app_metadata, 0x00, sizeof(esp_att_part_metadata_t));

    app_metadata->type = ESP_ATT_PART_TYPE_APP;
    app_metadata->secure_ver = ns_app_desc.secure_version;

    memcpy(app_metadata->ver, &ns_app_desc.version, sizeof(app_metadata->ver));
    memcpy(app_metadata->idf_ver, &ns_app_desc.idf_ver, sizeof(app_metadata->idf_ver));

    memcpy(&app_metadata->part_digest, &app_digest, sizeof(esp_att_part_digest_info_t));
    memcpy(&app_metadata->part_chip_rev, &app_chip_rev, sizeof(esp_att_part_chip_rev_t));

    return ESP_OK;
}

esp_err_t esp_att_utils_get_tee_claim_data(esp_att_part_metadata_t *tee_metadata)
{
#if ESP_TEE_BUILD
    esp_partition_pos_t tee_pos = {};
    esp_err_t err = esp_att_utils_get_active_part_pos(ESP_ATT_PART_TYPE_TEE, &tee_pos);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get running tee partition!");
        return err;
    }

    esp_att_part_digest_info_t tee_digest = {};
    err = esp_att_utils_get_part_digest(&tee_pos, &tee_digest);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get TEE image digest!");
        return err;
    }

    esp_app_desc_t tee_app_desc = {};
    err = esp_att_utils_get_part_app_desc(&tee_pos, &tee_app_desc);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get TEE partition description!");
        return err;
    }

    esp_att_part_chip_rev_t tee_chip_rev = {};
    err = esp_att_utils_get_part_chip_rev(&tee_pos, &tee_chip_rev);
        if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get TEE image chip rev!");
        return err;
    }

    /* Clearing and populating the TEE FW metadata */
    memset(tee_metadata, 0x00, sizeof(esp_att_part_metadata_t));

    tee_metadata->type = ESP_ATT_PART_TYPE_TEE;
    tee_metadata->secure_ver = tee_app_desc.secure_version;

    memcpy(tee_metadata->ver, &tee_app_desc.version, sizeof(tee_metadata->ver));
    memcpy(tee_metadata->idf_ver, &tee_app_desc.idf_ver, sizeof(tee_metadata->idf_ver));

    memcpy(&tee_metadata->part_digest, &tee_digest, sizeof(esp_att_part_digest_info_t));
    memcpy(&tee_metadata->part_chip_rev, &tee_chip_rev, sizeof(esp_att_part_chip_rev_t));

    return ESP_OK;
#else
    ESP_LOGE(TAG, "TEE not supported!");
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

/* ---------------------------------------------- JSON APIs ------------------------------------------------- */

esp_err_t esp_att_utils_header_to_json(const esp_att_token_hdr_t *tk_hdr, char **header_json)
{
    /* TODO: Add NULL check for the tk_hdr */
    if (header_json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char *json_buf = calloc(ESP_ATT_HDR_JSON_MAX_SIZE, sizeof(char));
    if (json_buf == NULL) {
        return ESP_ERR_NO_MEM;
    }

    json_gen_str_t json_gen;

    // Initialize the JSON string generator
    json_gen_str_start(&json_gen, json_buf, ESP_ATT_HDR_JSON_MAX_SIZE, NULL, NULL);

    // Start the top-level JSON object
    json_gen_start_object(&json_gen);

    json_gen_obj_set_string(&json_gen, "magic", ESP_ATT_TK_MAGIC_STR);
    json_gen_obj_set_string(&json_gen, "encr_alg", NULL);
    json_gen_obj_set_string(&json_gen, "sign_alg", ESP_ATT_TK_SIGN_ALG);

    json_gen_obj_set_int(&json_gen, "key_id", ESP_ATT_TK_KEY_ID);

    // End the top-level JSON object
    json_gen_end_object(&json_gen);

    // Finalize the JSON string generation
    json_gen_str_end(&json_gen);

    *header_json = json_buf;
    return ESP_OK;
}

esp_err_t esp_att_utils_metadata_to_json(const esp_att_part_metadata_t *metadata, char **claim_json)
{
    if (metadata == NULL || claim_json == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    char *json_buf = calloc(ESP_ATT_CLAIM_JSON_MAX_SIZE, sizeof(char));
    if (json_buf == NULL) {
        return ESP_ERR_NO_MEM;
    }

    json_gen_str_t json_gen;

    // Initialize the JSON string generator
    json_gen_str_start(&json_gen, json_buf, ESP_ATT_CLAIM_JSON_MAX_SIZE, NULL, NULL);

    // Start the top-level JSON object
    json_gen_start_object(&json_gen);

    // Add the properties within the "app" object
    json_gen_obj_set_int(&json_gen, "type", metadata->type);
    json_gen_obj_set_string(&json_gen, "ver", (char *)metadata->ver);
    json_gen_obj_set_string(&json_gen, "idf_ver", (char *)metadata->idf_ver);
    json_gen_obj_set_int(&json_gen, "secure_ver", metadata->secure_ver);

    // Add "part_chip_rev" object
    json_gen_push_object(&json_gen, "part_chip_rev");
    json_gen_obj_set_int(&json_gen, "min", metadata->part_chip_rev.min_chip_rev);
    json_gen_obj_set_int(&json_gen, "max", metadata->part_chip_rev.max_chip_rev);
    json_gen_pop_object(&json_gen);

    // Add "part_digest" object
    json_gen_push_object(&json_gen, "part_digest");
    json_gen_obj_set_int(&json_gen, "type", metadata->part_digest.type);
    json_gen_obj_set_int(&json_gen, "len", digest_type_to_len(metadata->part_digest.type));

    char calc_digest_hexstr[DIGEST_HEXSTR_LEN];
    hexbuf_to_hexstr(metadata->part_digest.calc_digest, sizeof(metadata->part_digest.calc_digest),
                        calc_digest_hexstr, sizeof(calc_digest_hexstr));
    json_gen_obj_set_string(&json_gen, "calc_digest", calc_digest_hexstr);

    json_gen_obj_set_bool(&json_gen, "digest_validated", metadata->part_digest.digest_validated);
    json_gen_obj_set_bool(&json_gen, "sign_verified", metadata->part_digest.sign_verified);
    json_gen_pop_object(&json_gen);

    // End the top-level JSON object
    json_gen_end_object(&json_gen);

    // Finalize the JSON string generation
    json_gen_str_end(&json_gen);

    *claim_json = json_buf;
    return ESP_OK;
}

/* TODO: The public key generated here needs to be authorized with the REE */
esp_err_t esp_att_utils_ecdsa_gen_keypair_secp256r1(esp_att_ecdsa_keypair_t *keypair)
{
    return gen_ecdsa_keypair_secp256r1(keypair);
}

esp_err_t esp_att_utils_ecdsa_get_pubkey(esp_att_ecdsa_keypair_t *keypair, char **pubkey_x_hexstr, char **pubkey_y_hexstr)
{
    if (keypair == NULL || pubkey_x_hexstr == NULL || pubkey_y_hexstr == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t pubkey_hexstr_len = sizeof(keypair->pub_key_x) * 2 + 1;
    *pubkey_x_hexstr = calloc(pubkey_hexstr_len, sizeof(uint8_t));
    if (*pubkey_x_hexstr == NULL) {
        return ESP_ERR_NO_MEM;
    }
    hexbuf_to_hexstr(keypair->pub_key_x, sizeof(keypair->pub_key_x), *pubkey_x_hexstr, pubkey_hexstr_len);

    pubkey_hexstr_len = sizeof(keypair->pub_key_y) * 2 + 1;
    *pubkey_y_hexstr = calloc(pubkey_hexstr_len, sizeof(uint8_t));
    if (*pubkey_y_hexstr == NULL) {
        free(*pubkey_x_hexstr);
        return ESP_ERR_NO_MEM;
    }
    hexbuf_to_hexstr(keypair->pub_key_y, sizeof(keypair->pub_key_y), *pubkey_y_hexstr, pubkey_hexstr_len);

    return ESP_OK;
}

esp_err_t esp_att_utils_ecdsa_get_sign(esp_att_ecdsa_keypair_t *keypair, uint8_t *data, size_t len, char **sign_r_hexstr, char **sign_s_hexstr)
{
    if (keypair == NULL || data == NULL || sign_r_hexstr == NULL || sign_s_hexstr == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (len == 0 ) {
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t err = ESP_FAIL;

    unsigned char digest[SHA256_DIGEST_SZ] = {0};
    int ret = mbedtls_sha256((const unsigned char *)data, len, digest, 0);
    if (ret != 0) {
        goto exit;
    }

    unsigned char sign_r[SECP256R1_ECDSA_KEY_LEN] = {0}, sign_s[SECP256R1_ECDSA_KEY_LEN] = {0};
    err = get_ecdsa_sign_secp256r1(keypair, digest, sizeof(digest), sign_r, sizeof(sign_r), sign_s, sizeof(sign_s));
    if (err != ESP_OK) {
        goto exit;
    }

    size_t sign_hexstr_len = SECP256R1_ECDSA_KEY_LEN * 2 + 1;

    *sign_r_hexstr = calloc(sign_hexstr_len, sizeof(char));
    if (*sign_r_hexstr == NULL) {
        err = ESP_ERR_NO_MEM;
        goto exit;
    }
    hexbuf_to_hexstr(sign_r, sizeof(sign_r), *sign_r_hexstr, sign_hexstr_len);

    *sign_s_hexstr = calloc(sign_hexstr_len, sizeof(char));
    if (*sign_s_hexstr == NULL) {
        free(sign_r_hexstr);
        err = ESP_ERR_NO_MEM;
        goto exit;
    }
    hexbuf_to_hexstr(sign_s, sizeof(sign_s), *sign_s_hexstr, sign_hexstr_len);

    err = ESP_OK;

exit:
    return err;
}
