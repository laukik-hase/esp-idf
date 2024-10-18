/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "esp_err.h"

#include "esp_flash_partitions.h"
#include "esp_app_desc.h"

#include "esp_attestation.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ESP_ATT_TK_MAGIC      0x44FEF7CC
#define ESP_ATT_TK_MAGIC_STR  "44fef7cc"
#define ESP_ATT_TK_SIGN_ALG   "ecdsa_secp256r1_sha256"

#define SECP256R1_ECDSA_KEY_LEN  (32)
#define SECP256R1_ECDSA_SIG_LEN  (64)

#define MAX_ECDSA_KEY_LEN  (32)
#define MAX_ECDSA_SIG_LEN  (64)

#define ESP_ATT_HDR_JSON_MAX_SZ     (128)

#define ESP_ATT_EAT_DEV_ID_SZ       (32)
#define ESP_ATT_CLAIM_JSON_MAX_SZ   (448)
#define ESP_ATT_EAT_JSON_MAX_SZ     (1344)

#define ESP_ATT_PUBKEY_JSON_MAX_SZ  (128)
#define ESP_ATT_SIGN_JSON_MAX_SZ    (192)

#define ESP_ATT_TK_MIN_SIZE         (ESP_ATT_HDR_JSON_MAX_SZ + ESP_ATT_EAT_JSON_MAX_SZ + ESP_ATT_PUBKEY_JSON_MAX_SZ + ESP_ATT_SIGN_JSON_MAX_SZ)

#if ESP_TEE_BUILD
#define ESP_ATT_TK_KEY_ID  (CONFIG_SECURE_TEE_ATT_KEY_SLOT_ID)
#else
#define ESP_ATT_TK_KEY_ID  (-1)
#endif

#if ESP_TEE_BUILD
#include "esp_tee_sha.h"
typedef esp_sha256_context esp_att_sha256_context;
#define esp_att_sha256_init             esp_sha256_init
#define esp_att_sha256_starts           esp_sha256_starts
#define esp_att_sha256_update           esp_sha256_update
#define esp_att_sha256_finish           esp_sha256_finish
#define esp_att_sha256_free             esp_sha256_free
#else
#include "mbedtls/sha256.h"
typedef mbedtls_sha256_context esp_att_sha256_context;
#define esp_att_sha256_init             mbedtls_sha256_init
#define esp_att_sha256_starts           mbedtls_sha256_starts
#define esp_att_sha256_update           mbedtls_sha256_update
#define esp_att_sha256_finish           mbedtls_sha256_finish
#define esp_att_sha256_free             mbedtls_sha256_free
#endif

typedef struct {
    uint32_t curve;
    uint8_t pvt_key[MAX_ECDSA_KEY_LEN];
    uint8_t pub_key_x[MAX_ECDSA_KEY_LEN];
    uint8_t pub_key_y[MAX_ECDSA_KEY_LEN];
} __attribute__((aligned(4))) __attribute__((__packed__)) esp_att_ecdsa_keypair_t;


/**
 * @brief
 *
 * @param hexbuf
 * @param hexbuf_sz
 * @param hexstr
 * @param hexstr_len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_hexbuf_to_hexstr(const void *hexbuf, size_t hexbuf_sz, char *hexstr, size_t hexstr_len);

/**
 * @brief
 *
 * @param btl_metadata
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_btl_claim_data(esp_att_part_metadata_t *btl_metadata);

/**
 * @brief
 *
 * @param app_metadata
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_app_claim_data(esp_att_part_metadata_t *app_metadata);

/**
 * @brief
 *
 * @param tee_metadata
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_tee_claim_data(esp_att_part_metadata_t *tee_metadata);

/**
 * @brief
 *
 * @param tk_hdr
 * @param header_json
 * @param len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_header_to_json(const esp_att_token_hdr_t *tk_hdr, char **header_json, int *len);

struct esp_att_sw_claim_list {
    struct _esp_att_sw_claim_list *slh_first;
};

/**
 * @brief
 *
 * @param head
 * @param cfg
 * @param eat_json
 * @param len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_eat_data_to_json(struct esp_att_sw_claim_list *head, const esp_att_token_cfg_t *cfg, char **eat_json, int *len);

/**
 * @brief
 *
 * @param keypair
 * @param pubkey_json
 * @param len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_pubkey_to_json(const esp_att_ecdsa_keypair_t *keypair, char **pubkey_json, int *len);

/**
 * @brief
 *
 * @param keypair
 * @param digest
 * @param digest_len
 * @param sign_json
 * @param len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_sign_to_json(const esp_att_ecdsa_keypair_t *keypair, const uint8_t *digest, const size_t digest_len, char **sign_json, int *len);

/**
 * @brief
 *
 * @param pvtkey
 * @param pubkey
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_gen_keypair_secp256r1(esp_att_ecdsa_keypair_t *keypair);

/**
 * @brief
 *
 * @param keypair
 * @param digest
 * @param len
 * @param sign_r_hexstr
 * @param sign_s_hexstr
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_get_sign(const esp_att_ecdsa_keypair_t *keypair, const uint8_t *digest, const size_t len,
                                       char **sign_r_hexstr, char **sign_s_hexstr);

/**
 * @brief
 *
 * @param keypair
 * @param pubkey_hexstr
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_get_pubkey(const esp_att_ecdsa_keypair_t *keypair, char **pubkey_hexstr);

/**
 * @brief
 *
 * @param keypair
 * @param digest
 * @param len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_get_pubkey_digest(const esp_att_ecdsa_keypair_t *keypair, uint8_t *digest, const size_t len);

#ifdef __cplusplus
}
#endif
