/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_ECDSA_SUPPORTED_KEY_LEN         32

#define MIN_SEC_ENC_SLOT_ID                 0
#define MAX_SEC_ENC_SLOT_ID                 14

/**
 * @brief
 *
 */
typedef struct {
    uint8_t pub_x[MAX_ECDSA_SUPPORTED_KEY_LEN];
    uint8_t pub_y[MAX_ECDSA_SUPPORTED_KEY_LEN];
} esp_tee_sec_enc_pubkey_t;

/**
 * @brief
 *
 */
typedef struct {
    uint8_t sign_r[MAX_ECDSA_SUPPORTED_KEY_LEN];
    uint8_t sign_s[MAX_ECDSA_SUPPORTED_KEY_LEN];
} esp_tee_sec_enc_sign_t;

/**
 * @brief
 *
 */
int esp_secure_enclave_init(void);

/**
 * @brief
 *
 * @param slot_id
 * @return int
 */
int esp_secure_enclave_gen_key(uint16_t slot_id);

/**
 * @brief
 *
 * @param slot_id
 * @param hash
 * @param hlen
 * @param out_sign
 *
 * @return int
 */
int esp_secure_enclave_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, esp_tee_sec_enc_sign_t *out_sign);

/**
 * @brief
 *
 * @param slot_id
 * @param pubkey
 *
 * @return int
 */
int esp_secure_enclave_get_pubkey(uint16_t slot_id, esp_tee_sec_enc_pubkey_t *pubkey);

/**
 * @brief
 *
 * @param slot_id
 *
 * @return int
 */
int esp_secure_enclave_is_slot_empty(uint16_t slot_id);

#ifdef __cplusplus
}
#endif
