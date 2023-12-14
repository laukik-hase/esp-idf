/*
 * SPDX-FileCopyrightText: 2022-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include "esp_tee.h"
#include "esp_hmac.h"
#include "esp_tee_sha.h"
#include "esp_tee_hmac.h"
#include "hal/sha_types.h"
#include "soc/soc_caps.h"

/* TBD: Currently HAMC calculation ignoring the key_id input parameter
 * and using the giben test key to generatet the MAC value.
 * Following could be the option to implement the key_id:
 * - Map the key_id to the eFuse block and read the key form eFuse.
 * - Maintain a key ring in trusted side where each key would be identify
 *   by key_id which would be pass as input parameter to HMAC calculation function.
 */

#define SHA_MD_MAX_SIZE         64  /* longest known is SHA512 */
#define SHA_BLK_MAX_SIZE        128 /* longest known is SHA512 */
#define HMAC_KEY_LEN_MAX        256 /* Maximum HMAC key length supported */
#define TEE_MAX_KEY_ID          4

static const char *TAG = "esp_tee_hmac";

/* HMAC test key ring. */
static const hmac_key hmac_key_ring[] = {
    {
        .key_id = 0,
        .key_len = 32,
        .key = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, },
    },
    {
        .key_id = 1,  /* NIST test vector count 45 */
        .key_len = 10,
        .key = {0x59, 0x78, 0x59, 0x28, 0xd7, 0x25, 0x16, 0xe3, 0x12, 0x72, },
    },
    {
        .key_id = 2,  /* NIST test vector count 31 */
        .key_len = 40,
        .key = {0x09, 0x67, 0x5f, 0x2d, 0xcc, 0x47, 0x83, 0xb5, 0x99, 0xf1, 0x8f, 0xb7, 0x65, 0x58, 0x36, 0x68, 0xa0, 0xfd, 0x8a, 0xe4, 0x09, 0x6f, 0x6f, 0xcd, 0xc6, 0x0d, 0x4f, 0x35, 0xb4, 0x13, 0x0f, 0xbe, 0xfc, 0xd5, 0x42, 0xff, 0xe7, 0x45, 0x9d, 0x2a, },
    },
    {
        .key_id = 3,  /* NIST test vector count 60 */
        .key_len = 100,
        .key = {0x57, 0xc2, 0xeb, 0x67, 0x7b, 0x50, 0x93, 0xb9, 0xe8, 0x29, 0xea, 0x4b, 0xab, 0xb5, 0x0b, 0xde, 0x55, 0xd0, 0xad, 0x59, 0xfe, 0xc3, 0x4a, 0x61, 0x89, 0x73, 0x80, 0x2b, 0x2a, 0xd9, 0xb7, 0x8e, 0x26, 0xb2, 0x04, 0x5d, 0xda, 0x78, 0x4d, 0xf3, 0xff, 0x90, 0xae, 0x0f, 0x2c, 0xc5, 0x1c, 0xe3, 0x9c, 0xf5, 0x48, 0x67, 0x32, 0x0a, 0xc6, 0xf3, 0xba, 0x2c, 0x6f, 0x0d, 0x72, 0x36, 0x04, 0x80, 0xc9, 0x66, 0x14, 0xae, 0x66, 0x58, 0x1f, 0x26, 0x6c, 0x35, 0xfb, 0x79, 0xfd, 0x28, 0x77, 0x4a, 0xfd, 0x11, 0x3f, 0xa5, 0x18, 0x7e, 0xff, 0x92, 0x06, 0xd7, 0xcb, 0xe9, 0x0d, 0xd8, 0xbf, 0x67, 0xc8, 0x44, 0xe2, 0x02, },
    },
};

typedef struct {
    union {
#if SOC_SHA_SUPPORT_SHA1
        esp_sha1_context sha1;
#endif
#if SOC_SHA_SUPPORT_SHA256
        esp_sha256_context sha256;
#endif
#if SOC_SHA_SUPPORT_SHA384 || SOC_SHA_SUPPORT_SHA512
        esp_sha512_context sha512;
#endif
    } sha_ctx;
    uint8_t hmac_ctx[2 * SHA_BLK_MAX_SIZE];
    uint32_t block_size; /*TBD: It could be taken from sha* context struct */
    uint32_t md_size;
} esp_tee_hmac_ctx_t;

int esp_tee_hmac_setup(hmac_key_id_t key_id, esp_sha_type sha_type, esp_tee_hmac_ctx_t *ctx)
{
    unsigned char *ipad, *opad;
    unsigned char sum[SHA_BLK_MAX_SIZE];
    size_t keylen;
    uint8_t hmac_key[HMAC_KEY_LEN_MAX];
    int ret = -1;

    keylen = hmac_key_ring[key_id].key_len;
    for (int i = 0; i < keylen; i++) {
        hmac_key[i] = hmac_key_ring[key_id].key[i];
    }

    /* Setup the HMAC key. */
    if (sha_type == SHA1) {

        ctx->block_size = 64;
        ctx->md_size = 20;

        if ( keylen > ctx->block_size ) {
            if ( ( ret = esp_sha1_starts( &ctx->sha_ctx.sha1 ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha1_update( &ctx->sha_ctx.sha1, hmac_key, keylen ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha1_finish( &ctx->sha_ctx.sha1, sum ) ) != 0 ) {
                return ret;
            }

            keylen = ctx->md_size;
            for (int i = 0; i < keylen; i++) {
                hmac_key[i] = sum[i];
            }
        }
    } else if (sha_type == SHA2_256) {

        ctx->block_size = 64;
        ctx->md_size = 32;

        if ( keylen > ctx->block_size ) {
            if ( ( ret = esp_sha256_starts( &ctx->sha_ctx.sha256, 0 ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha256_update( &ctx->sha_ctx.sha256, hmac_key, keylen ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha256_finish( &ctx->sha_ctx.sha256, sum ) ) != 0 ) {
                return ret;
            }

            keylen = ctx->md_size;
            for (int i = 0; i < keylen; i++) {
                hmac_key[i] = sum[i];
            }
        }
    }
#ifdef SOC_SHA_SUPPORT_SHA512
      else if (sha_type == SHA2_512) {

        ctx->block_size = 128;
        ctx->md_size = 64;

        if ( keylen > ctx->block_size ) {
            if ( ( ret = esp_sha512_starts( &ctx->sha_ctx.sha512, 0 ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha512_update( &ctx->sha_ctx.sha512, hmac_key, keylen ) ) != 0 ) {
                return ret;
            }
            if ( ( ret = esp_sha512_finish( &ctx->sha_ctx.sha512, sum ) ) != 0 ) {
                return ret;
            }

            keylen = ctx->md_size;
            for (int i = 0; i < keylen; i++) {
                hmac_key[i] = sum[i];
            }
        }
    }
#endif //SOC_SHA_SUPPORT_SHA512

    /* Prepare ipad, opad. */
    ipad = (unsigned char *) ctx->hmac_ctx;
    opad = (unsigned char *) ctx->hmac_ctx + ctx->block_size;

    memset( ipad, 0x36, ctx->block_size);
    memset( opad, 0x5C, ctx->block_size);

    for ( int i = 0; i < keylen; i++ ) {
        ipad[i] = (unsigned char)( ipad[i] ^ hmac_key[i] );
        opad[i] = (unsigned char)( opad[i] ^ hmac_key[i] );
    }

    return 0;
}

void esp_tee_hmac_init( esp_tee_hmac_ctx_t *ctx )
{
    memset( ctx, 0, sizeof( esp_tee_hmac_ctx_t ) );
}

int esp_tee_hmac_calculate(hmac_key_id_t key_id, esp_sha_type sha_type,
                           const void *message,
                           size_t message_len, uint8_t *hmac)
{
    esp_tee_hmac_ctx_t ctx;
    unsigned char tmp[SHA_MD_MAX_SIZE];
    int ret = -1;

    if (key_id > TEE_MAX_KEY_ID) {
        ESP_LOGE(TAG, "Invalid HMAC key!");
        return ret;
    }

    // Declare hmac_ctx for the given hash_type by calling esp_tee_hmac_setup()
    esp_tee_hmac_init(&ctx);

    if ( (ret = esp_tee_hmac_setup(key_id, sha_type, &ctx)) != 0) {
        return ret;
    }

    /* call sha1 APIs to generate sha1 HMAC */
    if (sha_type == SHA1) {

        esp_sha1_starts(&ctx.sha_ctx.sha1);
        if ( (ret = esp_sha1_update(&ctx.sha_ctx.sha1, ctx.hmac_ctx, ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha1_update(&ctx.sha_ctx.sha1, message, message_len)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha1_finish(&ctx.sha_ctx.sha1, tmp)) != 0) {
            return ret;
        }

        esp_sha1_starts(&ctx.sha_ctx.sha1);
        if ( (ret = esp_sha1_update(&ctx.sha_ctx.sha1, (ctx.hmac_ctx + ctx.block_size),
                                    ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha1_update(&ctx.sha_ctx.sha1, tmp, ctx.md_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha1_finish(&ctx.sha_ctx.sha1, hmac)) != 0) {
            return ret;
        }

    } else if (sha_type == SHA2_256) {

        /* call sha256 APIs to generate sha256 HMAC */
        esp_sha256_starts(&ctx.sha_ctx.sha256, 0);
        if ( (ret = esp_sha256_update(&ctx.sha_ctx.sha256, ctx.hmac_ctx, ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha256_update(&ctx.sha_ctx.sha256, message, message_len)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha256_finish(&ctx.sha_ctx.sha256, tmp)) != 0) {
            return ret;
        }

        esp_sha256_starts(&ctx.sha_ctx.sha256, 0);
        if ( (ret = esp_sha256_update(&ctx.sha_ctx.sha256, (ctx.hmac_ctx + ctx.block_size),
                                      ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha256_update(&ctx.sha_ctx.sha256, tmp, ctx.md_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha256_finish(&ctx.sha_ctx.sha256, hmac)) != 0) {
            return ret;
        }

    }
#ifdef SOC_SHA_SUPPORT_SHA512
       else if (sha_type == SHA2_512) {

        /* call sha512 APIs to generate sha512 HMAC */
        esp_sha512_starts(&ctx.sha_ctx.sha512, 0);
        if ( (ret = esp_sha512_update(&ctx.sha_ctx.sha512, ctx.hmac_ctx, ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha512_update(&ctx.sha_ctx.sha512, message, message_len)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha512_finish(&ctx.sha_ctx.sha512, tmp)) != 0) {
            return ret;
        }

        esp_sha512_starts(&ctx.sha_ctx.sha512, 0);
        if ( (ret = esp_sha512_update(&ctx.sha_ctx.sha512, (ctx.hmac_ctx + ctx.block_size),
                                      ctx.block_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha512_update(&ctx.sha_ctx.sha512, tmp, ctx.md_size)) != 0) {
            return ret;
        }
        if ( (ret = esp_sha512_finish(&ctx.sha_ctx.sha512, hmac)) != 0) {
            return ret;
        }
    }
#endif //SOC_SHA_SUPPORT_SHA512

    /* Return generated HMAC to *hmac */
    return 0;
}
