/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include "secure_service_def.h"
#include "hal/sha_types.h"
#include "hal/sha_hal.h"
#include "esp_tee.h"
#include "esp_err.h"
#include "esp_hmac.h"

typedef struct {
    uint8_t key_bytes;
    volatile uint8_t key_in_hardware; /* This variable is used for fault injection checks, so marked volatile to avoid optimisation */
    uint8_t key[32];
} esp_aes_context;

typedef enum {
    ESP_SHA1_STATE_INIT,
    ESP_SHA1_STATE_IN_PROCESS
} esp_sha1_state;

typedef enum {
    ESP_SHA256_STATE_INIT,
    ESP_SHA256_STATE_IN_PROCESS
} esp_sha256_state;

typedef enum {
    ESP_SHA512_STATE_INIT,
    ESP_SHA512_STATE_IN_PROCESS
} esp_sha512_state;

typedef struct {
    uint32_t total[2];          /*!< number of bytes processed  */
    uint32_t state[5];          /*!< intermediate digest state  */
    unsigned char buffer[64];   /*!< data block being processed */
    int first_block;            /*!< if first then true else false */
    esp_sha_type mode;
    esp_sha1_state sha_state;
} esp_sha1_context;

typedef struct {
    uint32_t total[2];          /*!< number of bytes processed  */
    uint32_t state[8];          /*!< intermediate digest state  */
    unsigned char buffer[64];   /*!< data block being processed */
    int first_block;           /*!< if first then true, else false */
    esp_sha_type mode;
    esp_sha256_state sha_state;
} esp_sha256_context;

typedef struct {
    uint64_t total[2];          /*!< number of bytes processed  */
    uint64_t state[8];          /*!< intermediate digest state  */
    unsigned char buffer[128];  /*!< data block being processed */
    int first_block;
    esp_sha_type mode;
    uint32_t t_val;             /*!< t_val for 512/t mode */
    esp_sha512_state sha_state;
} esp_sha512_context;

void __wrap_esp_aes_gdma_init(void)
{
    esp_tee_service_call(1, SS_ESP_AES_GDMA_INIT);
}

void __wrap_esp_aes_gdma_free(void)
{
    esp_tee_service_call(1, SS_ESP_AES_GDMA_FREE);
}

int __wrap_esp_aes_crypt_cbc(esp_aes_context *ctx,
                      int mode,
                      size_t length,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_CBC, ctx, mode, length, iv, input, output);
}

int __wrap_esp_aes_crypt_ctr(esp_aes_context *ctx,
                      size_t length,
                      size_t *nc_off,
                      unsigned char nonce_counter[16],
                      unsigned char stream_block[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_tee_service_call(8, SS_ESP_AES_CRYPT_CTR, ctx, length, nc_off, nonce_counter, stream_block, input, output);
}

int __wrap_esp_aes_crypt_cfb8(esp_aes_context *ctx,
                       int mode,
                       size_t length,
                       unsigned char iv[16],
                       const unsigned char *input,
                       unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_CFB8, ctx,
                    mode, length, iv, input, output);
}

int __wrap_esp_aes_crypt_cfb128(esp_aes_context *ctx,
                         int mode,
                         size_t length,
                         size_t *iv_off,
                         unsigned char iv[16],
                         const unsigned char *input,
                         unsigned char *output )
{
    return esp_tee_service_call(8, SS_ESP_AES_CRYPT_CFB128, (uint32_t)ctx,
             mode, length, iv_off, iv, (uint32_t)input, (uint32_t)output);
}

int __wrap_esp_aes_crypt_ofb(esp_aes_context *ctx,
                      size_t length,
                      size_t *iv_off,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_OFB, (uint32_t)ctx, length,
                                 iv_off, iv, (uint32_t)input, (uint32_t)output);
}

int __wrap_esp_aes_crypt_ecb(esp_aes_context *ctx,
                      int mode,
                      const unsigned char input[16],
                      unsigned char output[16] )
{
    return esp_tee_service_call(5, SS_ESP_AES_CRYPT_ECB,
                          (uint32_t)ctx, (uint32_t)mode,
                          (uint32_t)input, (uint32_t)output);
}

void __wrap_esp_rom_route_intr_matrix(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    esp_tee_service_call(4, SS_ESP_ROM_ROUTE_INTR_MATRIX, cpu_no, model_num, intr_num);
}

int __wrap_esp_aes_block_operation(int mode, const unsigned char *input, unsigned char *output)
{
    return esp_tee_service_call(4, SS_ESP_AES_BLOCK_OPERATION, mode,
            (uint32_t)input, (uint32_t)output);
}

int __wrap_esp_sha1_update(esp_sha1_context *ctx, const unsigned char *input, size_t ilen)
{
    return esp_tee_service_call(4, SS_ESP_SHA1_UPDATE,
                   (uint32_t)ctx, (uint32_t)input,
                   (uint32_t)ilen);
}

int __wrap_esp_sha1_finish(esp_sha1_context *ctx, unsigned char output[20])
{
    return esp_tee_service_call(3, SS_ESP_SHA1_FINISH,
                   (uint32_t)ctx, (uint32_t)output);
}

int __wrap_esp_sha256_update( esp_sha256_context *ctx, const unsigned char *input,
                               size_t ilen )
{
    return esp_tee_service_call(4, SS_ESP_SHA256_UPDATE,
                   (uint32_t)ctx, (uint32_t)input,
                   (uint32_t)ilen);
}

int __wrap_esp_sha256_finish( esp_sha256_context *ctx, unsigned char output[32] )
{
    return esp_tee_service_call(3, SS_ESP_SHA256_FINISH,
                   (uint32_t)ctx, (uint32_t)output);
}

int __wrap_esp_sha512_update( esp_sha512_context *ctx, const unsigned char *input,
                               size_t ilen )
{
    return esp_tee_service_call(4, SS_ESP_SHA512_UPDATE,
                   (uint32_t)ctx, (uint32_t)input,
                   (uint32_t)ilen);
}

int __wrap_esp_sha512_finish( esp_sha512_context *ctx, unsigned char output[64] )
{
    return esp_tee_service_call(3, SS_ESP_SHA512_FINISH,
                   (uint32_t)ctx, (uint32_t)output);
}

void __wrap_esp_sha(esp_sha_type sha_type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    esp_tee_service_call(5, SS_ESP_SHA,
                   (uint32_t)sha_type, (uint32_t)input,
                   (uint32_t)ilen, (uint32_t)output);
}

esp_err_t __wrap_esp_tee_hmac_calculate(hmac_key_id_t key_id,
                             esp_sha_type sha_type,
                             const void *message,
                             size_t message_len,
                             uint8_t *hmac)
{
    return esp_tee_service_call(6, SS_ESP_TEE_HMAC_CALCULATE, (uint32_t)key_id, (uint32_t)sha_type,
                   (uint32_t)message, (uint32_t)message_len,
                   (uint32_t)hmac);
}

uint32_t __wrap_esp_random(void)
{
    return esp_tee_service_call(1, SS_ESP_RANDOM);
}

void __wrap_esp_fill_random(void *buf, size_t len)
{
    esp_tee_service_call(3, SS_ESP_FILL_RANDOM, (uint32_t)buf,
                         (uint32_t)len);
}

esp_err_t esp_tee_hmac_calculate(hmac_key_id_t key_id,
                             esp_sha_type sha_type,
                             const void *message,
                             size_t message_len,
                             uint8_t *hmac)
{
    return esp_tee_service_call(6, SS_ESP_TEE_HMAC_CALCULATE, (uint32_t)key_id, (uint32_t)sha_type,
                   (uint32_t)message, (uint32_t)message_len,
                   (uint32_t)hmac);
}
