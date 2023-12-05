/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#define MAX_ECDSA_SUPPORTED_KEY_LEN         32

typedef struct {
    uint8_t pub_x[MAX_ECDSA_SUPPORTED_KEY_LEN];
    uint8_t pub_y[MAX_ECDSA_SUPPORTED_KEY_LEN];
} sec_enc_pubkey_t;

void esp_secure_enclave_init(void);

int esp_secure_enclave_gen_key(uint16_t slot_id);

int esp_secure_enclave_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, uint8_t *out_sign, size_t buf_len);

int esp_secure_enclave_get_pubkey(uint16_t slot_id, sec_enc_pubkey_t *pubkey);

int esp_secure_enclave_is_slot_empty(uint16_t slot_id);

#ifdef __cplusplus
}
#endif
