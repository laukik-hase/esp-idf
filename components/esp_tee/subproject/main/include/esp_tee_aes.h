/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/*
 * This file is deried from components/mbedtls/port/include/aes/esp_aes.h
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * \brief          AES context structure
 *
 */
typedef struct {
    uint8_t key_bytes;
    /* This variable is used for fault injection checks,
     * so marked volatile to avoid optimisation.
     */
    volatile uint8_t key_in_hardware;
    uint8_t key[32];
} esp_aes_context;

/**
 * @brief          AES-CBC buffer encryption/decryption
 *                 Length should be a multiple of the block
 *                 size (16 bytes)
 *
 * @param ctx      AES context
 * @param mode     AES_ENCRYPT or AES_DECRYPT
 * @param length   length of the input data
 * @param iv       initialization vector (updated after use)
 * @param input    buffer holding the input data
 * @param output   buffer holding the output data
 *
 * @return         0 on success, a negative error code on failure.
 */
int esp_aes_crypt_cbc(esp_aes_context *ctx,
                      int mode,
                      size_t length,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output );

/**
 * @brief               AES-CTR buffer encryption/decryption
 *
 * @param ctx           AES context
 * @param length        The length of the data
 * @param nc_off        The offset in the current stream_block (for resuming
 *                      within current cipher stream). The offset pointer to
 *                      should be 0 at the start of a stream.
 * @param nonce_counter The 128-bit nonce and counter.
 * @param stream_block  The saved stream-block for resuming. Is overwritten
 *                      by the function.
 * @param input         The input data stream
 * @param output        The output data stream
 *
 * @return              0 on success, a negative error code on failure.
 */
int esp_aes_crypt_ctr(esp_aes_context *ctx,
                      size_t length,
                      size_t *nc_off,
                      unsigned char nonce_counter[16],
                      unsigned char stream_block[16],
                      const unsigned char *input,
                      unsigned char *output );

/**
 * @brief          AES-CFB8 buffer encryption/decryption.
 *
 * @param ctx      AES context
 * @param mode     AES_ENCRYPT or AES_DECRYPT
 * @param length   length of the input data
 * @param iv       initialization vector (updated after use)
 * @param input    buffer holding the input data
 * @param output   buffer holding the output data
 *
 * @return         0 on success, a negative error code on failure.
 */
int esp_aes_crypt_cfb8(esp_aes_context *ctx,
                       int mode,
                       size_t length,
                       unsigned char iv[16],
                       const unsigned char *input,
                       unsigned char *output );

/**
 * @brief          AES-CFB128 buffer encryption/decryption.
 *
 * @param ctx      AES context
 * @param mode     AES_ENCRYPT or AES_DECRYPT
 * @param length   length of the input data
 * @param iv_off   offset in IV (updated after use)
 * @param iv       initialization vector (updated after use)
 * @param input    buffer holding the input data
 * @param output   buffer holding the output data
 *
 * @return         0 on success, a negative error code on failure.
 */
int esp_aes_crypt_cfb128(esp_aes_context *ctx,
                         int mode,
                         size_t length,
                         size_t *iv_off,
                         unsigned char iv[16],
                         const unsigned char *input,
                         unsigned char *output );

/**
 * @brief       This function performs an AES-OFB (Output Feedback Mode)
 *              encryption or decryption operation.
 *
 * @param ctx      The AES context to use for encryption or decryption.
 *                 It must be initialized and bound to a key.
 * @param length   The length of the input data.
 * @param iv_off   The offset in IV (updated after use).
 *                 It must point to a valid \c size_t.
 * @param iv       The initialization vector (updated after use).
 *                 It must be a readable and writeable buffer of \c 16 Bytes.
 * @param input    The buffer holding the input data.
 *                 It must be readable and of size \p length Bytes.
 * @param output   The buffer holding the output data.
 *                 It must be writeable and of size \p length Bytes.
 *
 * @return         0 on success, a negative error code on failure.
 */
int esp_aes_crypt_ofb(esp_aes_context *ctx,
                      size_t length,
                      size_t *iv_off,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output );

/**
 * @brief          AES-ECB block encryption/decryption
 *
 * @param ctx      AES context
 * @param mode     AES_ENCRYPT or AES_DECRYPT
 * @param input    16-byte input block
 * @param output   16-byte output block
 *
 * @return         0 on success, a negative error code on failure.
 */
int esp_aes_crypt_ecb(esp_aes_context *ctx,
                      int mode,
                      const unsigned char *input,
                      unsigned char *output);

#ifdef __cplusplus
}
#endif
