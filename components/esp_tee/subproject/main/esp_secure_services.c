/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdarg.h>
#include "soc/world_controller_reg.h"
#include "esp_tee_pms_int.h"
#include "xtensa/hal.h"
#include "xtensa/corebits.h"
#include "xtensa/xtruntime.h"
#include "esp_cpu.h"
#include "esp_tee_test.h"
#include "esp_tee_aes.h"
#include "esp_tee_sha.h"
#include "esp_tee_hmac.h"
#include "esp_tee_random.h"
#include "esp_tee.h"
#include "secure_service_def.h"
#include "esp_tee_test.h"

#define ESP_TEE_MAX_INPUT_ARG 10

extern uint32_t w1_rtn;

static bool _pms_isr_init[CONFIG_SOC_CPU_CORES_NUM];

typedef void (*secure_service_t)(void);

extern const secure_service_t tee_secure_service_table[];

void _ss_invalid_secure_service(void)
{
    assert(0);
}

void _ss_esp_aes_gdma_init(void)
{
    esp_aes_gdma_init();
}

void _ss_esp_aes_gdma_free(void)
{
    esp_aes_gdma_free();
}

int _ss_esp_aes_crypt_cbc(esp_aes_context *ctx,
                      int mode,
                      size_t length,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_aes_crypt_cbc(ctx, mode, length, iv, input, output);
}

int _ss_esp_aes_crypt_ctr(esp_aes_context *ctx,
                      size_t length,
                      size_t *nc_off,
                      unsigned char nonce_counter[16],
                      unsigned char stream_block[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_aes_crypt_ctr(ctx, length, nc_off, nonce_counter, stream_block, input, output);
}

int _ss_esp_aes_crypt_cfb8(esp_aes_context *ctx,
                       int mode,
                       size_t length,
                       unsigned char iv[16],
                       const unsigned char *input,
                       unsigned char *output )
{
    return esp_aes_crypt_cfb8(ctx, mode, length, iv, input, output);
}

int _ss_esp_aes_crypt_cfb128(esp_aes_context *ctx,
                         int mode,
                         size_t length,
                         size_t *iv_off,
                         unsigned char iv[16],
                         const unsigned char *input,
                         unsigned char *output )
{
    return esp_aes_crypt_cfb128(ctx, mode, length, iv_off, iv, input, output);
}

int _ss_esp_aes_crypt_ofb(esp_aes_context *ctx,
                      size_t length,
                      size_t *iv_off,
                      unsigned char iv[16],
                      const unsigned char *input,
                      unsigned char *output )
{
    return esp_aes_crypt_ofb(ctx, length, iv_off, iv, input, output);
}

int _ss_esp_aes_crypt_ecb(esp_aes_context *ctx,
                      int mode,
                      const unsigned char input[16],
                      unsigned char output[16] )
{
    return esp_aes_crypt_ecb(ctx, mode, input, output);
}

void _ss_esp_rom_route_intr_matrix(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    return tee_intr_matrix_set(cpu_no, model_num, intr_num);
}

int _ss_esp_aes_block_operation(int mode, const unsigned char *input, unsigned char *output)
{
    return esp_aes_block_operation(mode, input, output);
}

int _ss_esp_sha1_update(esp_sha1_context *ctx, const unsigned char *input, size_t ilen)
{
    return esp_sha1_update(ctx, input, ilen);
}

int _ss_esp_sha1_finish(esp_sha1_context *ctx, unsigned char output[20])
{
    return esp_sha1_finish(ctx, output);
}

int _ss_esp_sha256_update( esp_sha256_context *ctx, const unsigned char *input,
                               size_t ilen )
{
    return esp_sha256_update(ctx, input, ilen);
}

int _ss_esp_sha256_finish( esp_sha256_context *ctx, unsigned char output[32] )
{
    return esp_sha256_finish(ctx, output);
}

int _ss_esp_sha512_update( esp_sha512_context *ctx, const unsigned char *input,
                               size_t ilen )
{
    return esp_sha512_update(ctx, input, ilen);
}

int _ss_esp_sha512_finish( esp_sha512_context *ctx, unsigned char output[64] )
{
    return esp_sha512_finish(ctx, output);
}

void _ss_esp_sha(esp_sha_type sha_type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    esp_sha(sha_type, input, ilen, output);
}

esp_err_t _ss_esp_tee_hmac_calculate(hmac_key_id_t key_id,
                             esp_sha_type sha_type,
                             const void *message,
                             size_t message_len,
                             uint8_t *hmac)
{
    return esp_tee_hmac_calculate(key_id, sha_type,
                   message, message_len, hmac);
}

uint32_t _ss_esp_random(void)
{
    return esp_random();
}

void _ss_esp_fill_random(void *buf, size_t len)
{
    esp_fill_random(buf, len);
}

void _ss_tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    tee_intr_matrix_set(cpu_no, model_num, intr_num);
}

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_add (uint32_t a, uint32_t b)
{
    return esp_tee_service_add(a, b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_sub (uint32_t a, uint32_t b)
{
    return esp_tee_service_sub(a, b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_mul (uint32_t a, uint32_t b)
{
    return esp_tee_service_mul(a, b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_div (uint32_t a, uint32_t b)
{
    return esp_tee_service_div(a, b);
}

uint32_t _ss_tee_timer_init(uint32_t enable)
{
    return tee_timer_init(enable);
}

int _ss_esp_tee_secure_int_test(void)
{
    return esp_tee_secure_int_test();
}

int _ss_esp_tee_non_secure_int_test(volatile uint32_t* volatile ns_int_count)
{
    return esp_tee_non_secure_int_test(ns_int_count);
}

int _ss_esp_tee_test_int_count(uint32_t *secure_int_count)
{
    return esp_tee_test_int_count(secure_int_count);
}
#endif

/**
 * @brief Entry point to the TEE binary during secure service call. It decipher the call and dispatch it
 *        to corresponding Secure Service API in secure world.
 */
int esp_tee_service_dispatcher(int argc, va_list ap)
{
    uint32_t sid, argv[10], *argp;
    void *fp_secure_service;
    int ret = -1;

    /* Permission violation interrupts are enabled from here so that it can be enabled on their respective cores */
    int core = esp_cpu_get_core_id();
    if (!_pms_isr_init[core]) {
        esp_tee_pms_sram_int_enable(core);
        esp_tee_pms_pif_int_enable(core);
        _pms_isr_init[core] = 1;
    }

    if(argc > ESP_TEE_MAX_INPUT_ARG) {
        tee_printf("Input arguments overflow! Receved %d, Permitted %d \n",
                    argc, ESP_TEE_MAX_INPUT_ARG);
        ret = -1;
        goto return_to_w1;
    }

    sid = va_arg(ap, uint32_t);
    argc--;

    if(sid >= MAX_SECURE_SERVICES) {
        tee_printf("Invalid Service ID!\n");
        ret = -1;
        va_end(ap);
        goto return_to_w1;
    }

    fp_secure_service = (void *)tee_secure_service_table[sid];

    for(int i = 0; (i<argc); i++) {
       argv[i] = va_arg(ap, uint32_t);
    }
    argp = &argv[0];

    asm volatile(
        "mov a2, %3 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a10, %2, 0 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a11, %2, 4 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a12, %2, 8 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a13, %2, 12 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a14, %2, 16 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a15, %2, 20 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "addi %2, %2, 24 \n\t" \
        "mov a3, a1 \n\t" \
        "loop: \n\t" \
        "l32i a4, %2, 0 \n\t" \
        "s32i a4, a3, 0 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "addi a3, a3, 4 \n\t" \
        "addi %2, %2, 4 \n\t" \
        "bnez a2, loop \n\t" \

        "service_call: \n\t" \
        "callx8 %4 \n\t" \
        "mov %0, a10 \n\t" \
        : "=r"(ret), "=r"(argp)
        : "r"(argp), "r"(argc), "r"(fp_secure_service)
        : "a2", "a3", "a4", "a10", "a11", "a12", "a13", "a14", "a15"
    );

return_to_w1:


    /* Spill live register frame into stack before leaving the secure world.
     * This is to prevent from leaking any data from secure world to
     * non-secure world through live frame in physical register file.
     */
    xthal_window_spill();


    /* Keep all the interrupt silent during context switch process. */
    uint32_t r1, r2;
    r1=r2=0;
    asm volatile(
        "rsr %1, PS \n\t" \
        "movi %2, "XTSTR(PS_INTLEVEL_MASK)" \n\t" \
        "or  %1, %1, %2 \n\t" \
        "wsr %1, PS \n\t" \
        : "=r"(r1), "=r"(r2)
        : "r"(r1), "r"(r2)
    );

    /* Configure world controller to return to World1 */
    esp_tee_world_ctrl_config(w1_rtn);

    return ret;
}
