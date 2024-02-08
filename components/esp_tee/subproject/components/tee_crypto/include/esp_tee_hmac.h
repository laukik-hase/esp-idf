/*
 * SPDX-FileCopyrightText: 2022-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_hmac.h"

/* HMAC key ring. */
typedef struct {
    uint8_t  key_id;
    uint32_t key_len;
    uint8_t  key[256];
} hmac_key;

/**
 * @brief
 * Calculate the HMAC of a given message on TEE side.
 *
 * Calculate the HMAC \c hmac of a given message \c message with length \c message_len.
 * SHA1, SHA256, SHA512 can be used for the calculation (on ESP32S3).
 *
 * @note Uses the HMAC peripheral in "upstream" mode.
 *
 * @param key_id Determines which of the 6 key blocks in the efuses should be used for the HMAC calcuation.
 *        The corresponding purpose field of the key block in the efuse must be set to the HMAC upstream purpose value.
 * @param sha_type SHA algorithm to be used for the HMAC calculation
 * @param message the message for which to calculate the HMAC
 * @param message_len message length
 * @param [out] hmac the hmac result; the buffer behind the provided pointer must be 32 bytes long
 *
 * @return
 *      * 0, if the calculation was successful,
 *      * < 0, if the hmac calculation failed
 */
int esp_tee_hmac_calculate(hmac_key_id_t key_id, esp_sha_type sha_type,
                           const void *message,
                           size_t message_len, uint8_t *hmac);

#ifdef __cplusplus
}
#endif
