/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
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

typedef struct {
    uint32_t curve;
    uint8_t pvt_key[MAX_ECDSA_KEY_LEN];
    uint8_t pub_key_x[MAX_ECDSA_KEY_LEN];
    uint8_t pub_key_y[MAX_ECDSA_KEY_LEN];
} __attribute__((aligned(4))) __attribute__((__packed__)) esp_att_ecdsa_keypair_t;

/**
 * @brief
 *
 * @param fw_type
 * @param pos
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_active_part_pos(esp_att_part_type_t part_type, esp_partition_pos_t *active_pos);

/**
 * @brief
 *
 * @param pos
 * @param chip_rev
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_fw_chip_rev(const esp_partition_pos_t *pos, esp_att_part_chip_rev_t *chip_rev);

/**
 * @brief
 *
 * @param pos
 * @param app_desc
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_part_app_desc(const esp_partition_pos_t *pos, esp_app_desc_t *app_desc);

/**
 * @brief
 *
 * @param pos
 * @param fw_digest
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_get_part_digest(const esp_partition_pos_t *pos, esp_att_part_digest_info_t *part_digest);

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
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_header_to_json(const esp_att_token_hdr_t *tk_hdr, char **header_json);

/**
 * @brief
 *
 * @param metadata
 * @param claim_json
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_metadata_to_json(const esp_att_part_metadata_t *metadata, char **claim_json);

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
 * @param data
 * @param len
 * @param sign_r_hexstr
 * @param sign_s_hexstr
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_get_sign(esp_att_ecdsa_keypair_t *keypair, uint8_t *data, size_t len, char **sign_r_hexstr, char **sign_s_hexstr);

/**
 * @brief
 *
 * @param keypair
 * @param pubkey_x_hexstr
 * @param pubkey_y_hexstr
 *
 * @return esp_err_t
 */
esp_err_t esp_att_utils_ecdsa_get_pubkey(esp_att_ecdsa_keypair_t *keypair, char **pubkey_x_hexstr, char **pubkey_y_hexstr);

#ifdef __cplusplus
}
#endif
