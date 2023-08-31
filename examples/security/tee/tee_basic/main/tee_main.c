/* Trusted Execution Environment (TEE) Example
 *
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */

#include <stdio.h>
#include <string.h>
#include <inttypes.h>

#include "esp_log.h"
#include "esp_tee.h"
#include "esp_tee_test.h"
#include "aes/esp_aes.h"
#include "secure_service_num.h"

/*
 * Example to show the TEE Secure Service call form non-secure world.
 * This example performs the AES encryption/description by calling
 * secure service in TEE. TEE in turn perform AES operation in ECB mode
 * using the key protected by TEE. Result of the AES operation return in
 * the provided buffer residing in non-secure world.
 *
 * This example is derived from AES MCT described here:
 * https://csrc.nist.gov/CSRC/media/Projects/
 * Cryptographic-Algorithm-Validation-Program/documents/aes/AESAVS.pdf
 */

static const char *TAG = "tee_example";

static unsigned char enc_output[16] = {
    0xC3, 0x4C, 0x05, 0x2C, 0xC0, 0xDA, 0x8D, 0x73,
    0x45, 0x1A, 0xFE, 0x5F, 0x03, 0xBE, 0x29, 0x7F
};

static unsigned char dec_output[16] = {
    0x44, 0x41, 0x6A, 0xC2, 0xD1, 0xF5, 0x3C, 0x58,
    0x33, 0x03, 0x91, 0x7E, 0x6B, 0xE9, 0xEB, 0xE0
};

void esp_aes_operation(void)
{
    uint32_t ret = 0x00;
    unsigned char input[AES_BLOCK_BYTES] = {0};

    /* Call TEE Secure Service for encryption. */
    for (int i = 0; i < 10000; i++) {
        ret = esp_tee_service_call(4, SS_ESP_AES_BLOCK_OPERATION, ESP_AES_ENCRYPT,
                                   (uint32_t)input, (uint32_t)input);
    }

    /* Compare the ciphertext with the expected ciphertext. */
    if ((ret) || (memcmp(input, enc_output, AES_BLOCK_BYTES) != 0)) {
        ESP_LOGE(TAG, "AES encryption operation failed - return status: %" PRIu32, ret);
    } else {
        ESP_LOGI(TAG, "AES encryption operation passed!");
    }

    /* Call TEE Secure Service for decryption. */
    memset(input, 0, AES_BLOCK_BYTES);

    for (int i = 0; i < 10000; i++) {
        ret = esp_tee_service_call(4, SS_ESP_AES_BLOCK_OPERATION, ESP_AES_DECRYPT,
                                   (uint32_t)input, (uint32_t)input);
    }

    /* Compare the plaintext with the expected plaintext. */
    if ((ret) || (memcmp( input, dec_output, 16 ) != 0)) {
        ESP_LOGE(TAG, "AES decryption operation failed - return status: %" PRIu32, ret);
    } else {
        ESP_LOGI(TAG, "AES decryption operation passed!");
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Example to perform AES operation on TEE side...");
    esp_aes_operation();
}
