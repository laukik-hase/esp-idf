/*
 * SPDX-FileCopyrightText: 2022-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <sys/param.h>

#include "esp_attr.h"
#include "esp_memory_utils.h"
#include "esp_private/panic_reason.h"

#include "soc/periph_defs.h"
#include "soc/soc_caps.h"

#include "hal/clk_gate_ll.h"
#include "hal/sha_hal.h"
#include "hal/clk_gate_ll.h"
#include "hal/gdma_ll.h"

#include "esp_tee.h"
#include "esp_tee_sha.h"

#ifdef CONFIG_IDF_TARGET_ESP32S3
#include "xtensa/xtensa_context.h"
#include "soc/world_controller_reg.h"
#endif

/* Enable SHA peripheral */
void esp_sha_acquire_hardware(void)
{
    /* Enable SHA and DMA hardware */
    periph_ll_enable_clk_clear_rst(PERIPH_SHA_MODULE);
}

/* Disable SHA peripheral */
void esp_sha_release_hardware(void)
{
    /* Disable SHA and DMA hardware */
    periph_ll_disable_clk_set_rst(PERIPH_SHA_MODULE);
}

/* ---------------------------------------------- SHA1 Implementation ------------------------------------------------- */

static const char *TAG = "esp_tee_sha";

/*
 * 32-bit integer manipulation macros (big endian)
 */

#ifndef PUT_UINT32_BE
#define PUT_UINT32_BE(n,b,i)                            \
{                                                       \
    (b)[(i)    ] = (unsigned char) ( (n) >> 24 );       \
    (b)[(i) + 1] = (unsigned char) ( (n) >> 16 );       \
    (b)[(i) + 2] = (unsigned char) ( (n) >>  8 );       \
    (b)[(i) + 3] = (unsigned char) ( (n)       );       \
}
#endif

void esp_sha1_init( esp_sha1_context *ctx )
{
    memset( ctx, 0, sizeof( esp_sha1_context ) );
}

void esp_sha1_free( esp_sha1_context *ctx )
{
    if ( ctx == NULL ) {
        return;
    }
    memset( ctx, 0, sizeof( esp_sha1_context ) );
}

/*
 * SHA-1 context setup
 */
int esp_sha1_starts( esp_sha1_context *ctx )
{
    ctx->total[0] = 0;
    ctx->total[1] = 0;

    memset( ctx, 0, sizeof( esp_sha1_context ) );
    ctx->mode = SHA1;

    return 0;
}

int esp_sha1_update( esp_sha1_context *ctx, const unsigned char *input, size_t ilen )
{
    int ret;
    size_t fill;
    uint32_t left, len, local_len = 0;

    if ( !ilen || (input == NULL)) {
        return 0;
    }

    left = ctx->total[0] & 0x3F;
    fill = 64 - left;

    ctx->total[0] += (uint32_t) ilen;
    ctx->total[0] &= 0xFFFFFFFF;

    if ( ctx->total[0] < (uint32_t) ilen ) {
        ctx->total[1]++;
    }

    if ( left && ilen >= fill ) {
        memcpy( (void *) (ctx->buffer + left), input, fill );

        input += fill;
        ilen  -= fill;
        left = 0;
        local_len = 64;
    }

    len = (ilen / 64) * 64;
    if ( len || local_len) {

        esp_sha_acquire_hardware();
        if (ctx->sha_state == ESP_SHA1_STATE_INIT) {
            ctx->first_block = true;

            ctx->sha_state = ESP_SHA1_STATE_IN_PROCESS;
        } else if (ctx->sha_state == ESP_SHA1_STATE_IN_PROCESS) {
            ctx->first_block = false;
            sha_hal_write_digest(SHA1, ctx->state);
        }

        ret = esp_sha_dma(ctx->mode, input, len,  ctx->buffer, local_len, ctx->first_block);

        sha_hal_read_digest(SHA1, ctx->state);

        esp_sha_release_hardware();

        if (ret != 0) {
            return ret;
        }

    }

    if ( ilen > 0 ) {
        memcpy( (void *) (ctx->buffer + left), input + len, ilen - len );
    }

    return 0;
}

/*
 * SHA-1 final digest
 */
static const unsigned char sha1_padding[64] = {
    0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

int esp_sha1_finish( esp_sha1_context *ctx, unsigned char output[20] )
{
    int ret;
    uint32_t last, padn;
    uint32_t high, low;
    unsigned char msglen[8];

    high = ( ctx->total[0] >> 29 )
           | ( ctx->total[1] <<  3 );
    low  = ( ctx->total[0] <<  3 );

    PUT_UINT32_BE( high, msglen, 0 );
    PUT_UINT32_BE( low,  msglen, 4 );

    last = ctx->total[0] & 0x3F;
    padn = ( last < 56 ) ? ( 56 - last ) : ( 120 - last );


    if ( ( ret = esp_sha1_update( ctx, sha1_padding, padn ) ) != 0 ) {
        return ret;
    }
    if ( ( ret = esp_sha1_update( ctx, msglen, 8 ) ) != 0 ) {
        return ret;
    }

    memcpy(output, ctx->state, 20);

    return ret;
}

/* ---------------------------------------------- SHA256 Implementation ------------------------------------------------- */

/*
 * 32-bit integer manipulation macros (big endian)
 */
#ifndef GET_UINT32_BE
#define GET_UINT32_BE(n,b,i)                            \
do {                                                    \
    (n) = ( (uint32_t) (b)[(i)    ] << 24 )             \
        | ( (uint32_t) (b)[(i) + 1] << 16 )             \
        | ( (uint32_t) (b)[(i) + 2] <<  8 )             \
        | ( (uint32_t) (b)[(i) + 3]       );            \
} while( 0 )
#endif

#ifndef PUT_UINT32_BE
#define PUT_UINT32_BE(n,b,i)                            \
do {                                                    \
    (b)[(i)    ] = (unsigned char) ( (n) >> 24 );       \
    (b)[(i) + 1] = (unsigned char) ( (n) >> 16 );       \
    (b)[(i) + 2] = (unsigned char) ( (n) >>  8 );       \
    (b)[(i) + 3] = (unsigned char) ( (n)       );       \
} while( 0 )
#endif

void esp_sha256_init( esp_sha256_context *ctx )
{
    memset( ctx, 0, sizeof( esp_sha256_context ) );
}

void esp_sha256_free( esp_sha256_context *ctx )
{
    if ( ctx == NULL ) {
        return;
    }
    memset( ctx, 0, sizeof( esp_sha256_context ) );
}

/*
 * SHA-256 context setup
 */
int esp_sha256_starts( esp_sha256_context *ctx, int is224 )
{
    memset( ctx, 0, sizeof( esp_sha256_context ) );

    if ( is224 ) {
        ctx->mode = SHA2_224;
    } else {
        ctx->mode = SHA2_256;
    }

    return 0;
}

int esp_sha256_update( esp_sha256_context *ctx, const unsigned char *input,
                       size_t ilen )
{
    int ret = 0;
    size_t fill;
    uint32_t left, len, local_len = 0;

    if ( ilen == 0 ) {
        return 0;
    }

    left = ctx->total[0] & 0x3F;
    fill = 64 - left;

    ctx->total[0] += (uint32_t) ilen;
    ctx->total[0] &= 0xFFFFFFFF;

    if ( ctx->total[0] < (uint32_t) ilen ) {
        ctx->total[1]++;
    }

    /* Check if any data pending from previous call to this API */
    if ( left && ilen >= fill ) {
        memcpy( (void *) (ctx->buffer + left), input, fill );

        input += fill;
        ilen  -= fill;
        left = 0;
        local_len = 64;
    }

    len = (ilen / 64) * 64;

    if ( len || local_len) {
        esp_sha_acquire_hardware();

        if (ctx->sha_state == ESP_SHA256_STATE_INIT) {
            ctx->first_block = true;
            ctx->sha_state = ESP_SHA256_STATE_IN_PROCESS;
        } else if (ctx->sha_state == ESP_SHA256_STATE_IN_PROCESS) {
            ctx->first_block = false;
            sha_hal_write_digest(ctx->mode, ctx->state);
        }

        ret = esp_sha_dma(ctx->mode, input, len,  ctx->buffer, local_len, ctx->first_block);

        sha_hal_read_digest(ctx->mode, ctx->state);

        esp_sha_release_hardware();

        if (ret != 0) {
            return ret;
        }
    }

    if ( ilen > 0 ) {
        memcpy( (void *) (ctx->buffer + left), input + len, ilen - len );
    }

    return 0;
}

/*
 * SHA-256 final digest
 */
static const unsigned char sha256_padding[64] = {
    0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

int esp_sha256_finish( esp_sha256_context *ctx, unsigned char output[32] )
{
    int ret;
    uint32_t last, padn;
    uint32_t high, low;
    unsigned char msglen[8];

    high = ( ctx->total[0] >> 29 )
           | ( ctx->total[1] <<  3 );
    low  = ( ctx->total[0] <<  3 );

    PUT_UINT32_BE( high, msglen, 0 );
    PUT_UINT32_BE( low,  msglen, 4 );

    last = ctx->total[0] & 0x3F;
    padn = ( last < 56 ) ? ( 56 - last ) : ( 120 - last );

    if ( ( ret = esp_sha256_update( ctx, sha256_padding, padn ) ) != 0 ) {
        return ret;
    }

    if ( ( ret = esp_sha256_update( ctx, msglen, 8 ) ) != 0 ) {
        return ret;
    }

    if (ctx->mode == SHA2_224) {
        memcpy(output, ctx->state, 28);
    } else {
        memcpy(output, ctx->state, 32);
    }

    return ret;
}

/* ---------------------------------------------- SHA512 Implementation ------------------------------------------------- */

#if SOC_SHA_SUPPORT_SHA512
/*
 * 64-bit integer manipulation macros (big endian)
 */
#ifndef PUT_UINT64_BE
#define PUT_UINT64_BE(n,b,i)                            \
{                                                       \
    (b)[(i)    ] = (unsigned char) ( (n) >> 56 );       \
    (b)[(i) + 1] = (unsigned char) ( (n) >> 48 );       \
    (b)[(i) + 2] = (unsigned char) ( (n) >> 40 );       \
    (b)[(i) + 3] = (unsigned char) ( (n) >> 32 );       \
    (b)[(i) + 4] = (unsigned char) ( (n) >> 24 );       \
    (b)[(i) + 5] = (unsigned char) ( (n) >> 16 );       \
    (b)[(i) + 6] = (unsigned char) ( (n) >>  8 );       \
    (b)[(i) + 7] = (unsigned char) ( (n)       );       \
}
#endif /* PUT_UINT64_BE */

void esp_sha512_init( esp_sha512_context *ctx )
{
    memset( ctx, 0, sizeof( esp_sha512_context ) );
}

void esp_sha512_free( esp_sha512_context *ctx )
{
    if ( ctx == NULL ) {
        return;
    }
    memset( ctx, 0, sizeof( esp_sha512_context ) );
}

/*
 * SHA-256 context setup
 */
int esp_sha512_starts( esp_sha512_context *ctx, int is384 )
{
    memset( ctx, 0, sizeof( esp_sha512_context ) );

    if ( is384 ) {
        ctx->mode = SHA2_384;
    } else {
        ctx->mode = SHA2_512;
    }

    return 0;
}
#endif //SOC_SHA_SUPPORT_SHA512

#if SOC_SHA_SUPPORT_SHA512_T
/* The initial hash value for SHA512/t is generated according to the
   algorithm described in the TRM, chapter SHA-Accelerator
*/
int esp_sha_512_t_init_hash(uint16_t t)
{
    uint32_t t_string = 0;
    uint8_t t0, t1, t2, t_len;

    if (t == 384) {
        ESP_LOGE(TAG, "Invalid t for SHA512/t, t = %u,cannot be 384", t);
        return -1;
    }

    if (t <= 9) {
        t_string = (uint32_t)((1 << 23) | ((0x30 + t) << 24));
        t_len = 0x48;
    } else if (t <= 99) {
        t0 = t % 10;
        t1 = (t / 10) % 10;
        t_string = (uint32_t)((1 << 15) | ((0x30 + t0) << 16) |
                              (((0x30 + t1) << 24)));
        t_len = 0x50;
    } else if (t <= 512) {
        t0 = t % 10;
        t1 = (t / 10) % 10;
        t2 = t / 100;
        t_string = (uint32_t)((1 << 7) | ((0x30 + t0) << 8) |
                              (((0x30 + t1) << 16) + ((0x30 + t2) << 24)));
        t_len = 0x58;
    } else {
        ESP_LOGE(TAG, "Invalid t for SHA512/t, t = %u, must equal or less than 512", t);
        return -1;
    }

    sha_hal_sha512_init_hash(t_string, t_len);

    return 0;
}

#endif //SOC_SHA_SUPPORT_SHA512_T

#if SOC_SHA_SUPPORT_SHA512
int esp_sha512_update( esp_sha512_context *ctx, const unsigned char *input,
                       size_t ilen )
{
    int ret;
    size_t fill;
    unsigned int left, len, local_len = 0;

    if ( ilen == 0 ) {
        return 0;
    }

    left = (unsigned int) (ctx->total[0] & 0x7F);
    fill = 128 - left;

    ctx->total[0] += (uint64_t) ilen;

    if ( ctx->total[0] < (uint64_t) ilen ) {
        ctx->total[1]++;
    }

    if ( left && ilen >= fill ) {
        memcpy( (void *) (ctx->buffer + left), input, fill );

        input += fill;
        ilen  -= fill;
        left = 0;
        local_len = 128;
    }

    len = (ilen / 128) * 128;

    if ( len || local_len) {

        esp_sha_acquire_hardware();

        if (ctx->sha_state == ESP_SHA512_STATE_INIT) {

            if (ctx->mode == SHA2_512T) {
                esp_sha_512_t_init_hash(ctx->t_val);
                ctx->first_block = false;
            } else {
                ctx->first_block = true;
            }
            ctx->sha_state = ESP_SHA512_STATE_IN_PROCESS;

        } else if (ctx->sha_state == ESP_SHA512_STATE_IN_PROCESS) {
            ctx->first_block = false;
            sha_hal_write_digest(ctx->mode, ctx->state);
        }

        ret = esp_sha_dma(ctx->mode, input, len, ctx->buffer, local_len, ctx->first_block);

        sha_hal_read_digest(ctx->mode, ctx->state);

        esp_sha_release_hardware();

        if (ret != 0) {
            return ret;
        }

    }

    if ( ilen > 0 ) {
        memcpy( (void *) (ctx->buffer + left), input + len, ilen - len );
    }

    return 0;
}

/*
 * SHA-512 final digest
 */
static const unsigned char sha512_padding[128] = {
    0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

int esp_sha512_finish( esp_sha512_context *ctx, unsigned char output[64] )
{
    int ret;
    size_t last, padn;
    uint64_t high, low;
    unsigned char msglen[16];

    high = ( ctx->total[0] >> 61 )
           | ( ctx->total[1] <<  3 );
    low  = ( ctx->total[0] <<  3 );

    PUT_UINT64_BE( high, msglen, 0 );
    PUT_UINT64_BE( low,  msglen, 8 );

    last = (size_t)( ctx->total[0] & 0x7F );
    padn = ( last < 112 ) ? ( 112 - last ) : ( 240 - last );

    if ( ( ret = esp_sha512_update( ctx, sha512_padding, padn ) ) != 0 ) {
        return ret;
    }

    if ( ( ret = esp_sha512_update( ctx, msglen, 16 ) ) != 0 ) {
        return ret;
    }

    if (ctx->mode == SHA2_384) {
        memcpy(output, ctx->state, 48);
    } else {
        memcpy(output, ctx->state, 64);
    }

    return ret;
}
#endif //SOC_SHA_SUPPORT_SHA512

/* ---------------------------------------------- SHA interface Implementation ------------------------------------------------- */

void esp_sha(esp_sha_type sha_type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    union {
#if SOC_SHA_SUPPORT_SHA1
        esp_sha1_context sha1;
#endif
#if SOC_SHA_SUPPORT_SHA224 || SOC_SHA_SUPPORT_SHA256
        esp_sha256_context sha256;
#endif
#if SOC_SHA_SUPPORT_SHA384 || SOC_SHA_SUPPORT_SHA512
        esp_sha512_context sha512;
#endif
    } ctx;

    int ret __attribute__((unused));
    if (input == NULL || output == NULL) {
        return;
    }
#if SOC_SHA_SUPPORT_SHA1
    if (sha_type == SHA1) {
        esp_sha1_init(&ctx.sha1);
        esp_sha1_starts(&ctx.sha1);
        if ( ( ret = esp_sha1_update(&ctx.sha1, input, ilen) ) != 0 ) {
            return;
        }
        if ( ( ret = esp_sha1_finish(&ctx.sha1, output) ) != 0 ) {
            return;
        }
        esp_sha1_free(&ctx.sha1);
        return;
    }
#endif //SOC_SHA_SUPPORT_SHA1

#if SOC_SHA_SUPPORT_SHA224
    if (sha_type == SHA2_224) {
        esp_sha256_init(&ctx.sha256);
        esp_sha256_starts(&ctx.sha256, 1);
        if ( ( ret = esp_sha256_update(&ctx.sha256, input, ilen) ) != 0 ) {
            return;
        }
        if ( ( ret = esp_sha256_finish(&ctx.sha256, output) ) != 0 ) {
            return;
        }
        esp_sha256_free(&ctx.sha256);
        return;
    }
#endif //SOC_SHA_SUPPORT_SHA224

#if SOC_SHA_SUPPORT_SHA256
    if (sha_type == SHA2_256) {
        esp_sha256_init(&ctx.sha256);
        esp_sha256_starts(&ctx.sha256, 0);
        if ( ( ret = esp_sha256_update(&ctx.sha256, input, ilen) ) != 0 ) {
            return;
        }
        if ( ( ret = esp_sha256_finish(&ctx.sha256, output) ) != 0 ) {
            return;
        }
        esp_sha256_free(&ctx.sha256);
        return;
    }
#endif //SOC_SHA_SUPPORT_SHA256

#if SOC_SHA_SUPPORT_SHA384
    if (sha_type == SHA2_384) {
        esp_sha512_init(&ctx.sha512);
        esp_sha512_starts(&ctx.sha512, 1);
        if ( ( ret = esp_sha512_update(&ctx.sha512, input, ilen) ) != 0 ) {
            return;
        }
        if ( ( ret = esp_sha512_finish(&ctx.sha512, output) ) != 0 ) {
            return;
        }
        esp_sha512_free(&ctx.sha512);
        return;
    }
#endif //SOC_SHA_SUPPORT_SHA384

#if SOC_SHA_SUPPORT_SHA512
    if (sha_type == SHA2_512) {
        esp_sha512_init(&ctx.sha512);
        esp_sha512_starts(&ctx.sha512, 0);
        if ( ( ret = esp_sha512_update(&ctx.sha512, input, ilen) ) != 0 ) {
            return;
        }
        if ( ( ret = esp_sha512_finish(&ctx.sha512, output) ) != 0 ) {
            return;
        }
        esp_sha512_free(&ctx.sha512);
        return;
    }
#endif //SOC_SHA_SUPPORT_SHA512

    ESP_LOGE(TAG, "SHA type %d not supported", (int)sha_type);
}
