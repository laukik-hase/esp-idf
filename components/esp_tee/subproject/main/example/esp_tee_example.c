/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include "esp_tee.h"
#include "esp_tee_aes.h"
#include "hal/aes_hal.h"

/*
 * Run a single 16 byte block of AES operation.
 * AES is protected by TEE and operation is initiated by TEE Secure Service call.
 */

const uint8_t key[16] = { 0 };

extern void esp_aes_acquire_hardware( void );
extern void esp_aes_release_hardware( void );

int esp_aes_block_operation(int mode, const unsigned char *input, unsigned char *output)
{
    int r = -1;
    esp_aes_context ctx;

    ctx.key_bytes = AES_128_KEY_BYTES;
    memcpy(ctx.key, key, ctx.key_bytes);
    ctx.key_in_hardware = 0;

    r = esp_aes_crypt_ecb(&ctx, mode, input, output);

    return r;
}
