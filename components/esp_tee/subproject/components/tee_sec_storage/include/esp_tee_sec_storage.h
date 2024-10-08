/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>
#include <stdint.h>

#define MIN_SEC_STG_SLOT_ID                 0    /*!< Minimum secure storage slot ID */
#define MAX_SEC_STG_SLOT_ID                 14   /*!< Maximum secure storage slot ID */

#define MAX_ECDSA_SUPPORTED_KEY_LEN         32   /*!< Maximum supported size for the ECDSA key */

/**
 * @brief Structure holding the X and Y components
 *        of the ECDSA public key
 *
 */
typedef struct {
    uint8_t pub_x[MAX_ECDSA_SUPPORTED_KEY_LEN];    /*!< X component */
    uint8_t pub_y[MAX_ECDSA_SUPPORTED_KEY_LEN];    /*!< Y component */
} __attribute__((__packed__)) esp_tee_sec_storage_pubkey_t;

/**
 * @brief Structure holding the R and S components
 *        of the ECDSA signature
 *
 */
typedef struct {
    uint8_t sign_r[MAX_ECDSA_SUPPORTED_KEY_LEN];    /*!< R component */
    uint8_t sign_s[MAX_ECDSA_SUPPORTED_KEY_LEN];    /*!< S component */
} __attribute__((__packed__)) esp_tee_sec_storage_sign_t;

/**
 * @brief Initialize the TEE secure storage partition
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_sec_storage_init(void);

/**
 * @brief Generate a public-private key pair and store it in the given secure storage slot
 *
 * @note If the slot already holds a key pair, the existing key pair will be overwritten.
 *
 * @param slot_id  secure storage slot ID
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_sec_storage_gen_key(uint16_t slot_id);

/**
 * @brief Generate and return the signature for the specified message digest using
 *        the key pair located in the given secure storage slot.
 *
 * @param[in]   slot_id   secure storage slot ID
 * @param[in]   hash      Message digest
 * @param[in]   hlen      Digest length
 * @param[out]  out_sign  Output context holding the signature
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_sec_storage_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, esp_tee_sec_storage_sign_t *out_sign);

/**
 * @brief  Return the public key for the given secure storage slot
 *
 * @param[in]   slot_id  secure storage slot ID
 * @param[out]  pubkey   Output context holding the public key
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_sec_storage_get_pubkey(uint16_t slot_id, esp_tee_sec_storage_pubkey_t *pubkey);

/**
 * @brief Check whether the given slot in the secure storage is empty or not
 *
 * @param slot_id  secure storage slot ID
 *
 * @return int   0: slot is empty; -1 otherwise.
 */
int esp_tee_sec_storage_is_slot_empty(uint16_t slot_id);

/**
 * @brief Erase the given secure storage slot
 *
 * @param slot_id secure storage slot ID
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_sec_storage_clear_slot(uint16_t slot_id);

#ifdef __cplusplus
}
#endif
