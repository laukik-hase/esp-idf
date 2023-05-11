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
#include "esp_tee_efuse.h"
#include "esp_tee_random.h"
#include "esp_tee.h"
#include "esp_efuse.h"
#include "esp_flash_encrypt.h"
#include "hal/efuse_hal.h"

#define ESP_TEE_MAX_INPUT_ARG 10

extern uint32_t w1_rtn;

static bool _pms_isr_init[CONFIG_SOC_CPU_CORES_NUM];

void (*const tee_secure_service_table[])(void) = {
    NULL,
    (void (*)(void)) &esp_aes_gdma_init,
    (void (*)(void)) &esp_aes_gdma_free,
    (void (*)(void)) &esp_aes_crypt_cbc,
    (void (*)(void)) &esp_aes_crypt_ctr,
    (void (*)(void)) &esp_aes_crypt_cfb8,
    (void (*)(void)) &esp_aes_crypt_cfb128,
    (void (*)(void)) &esp_aes_crypt_ofb,
    (void (*)(void)) &esp_aes_crypt_ecb,
    (void (*)(void)) &tee_intr_matrix_set,
    (void (*)(void)) &esp_aes_block_operation,
    (void (*)(void)) &esp_sha1_update,
    (void (*)(void)) &esp_sha1_finish,
    (void (*)(void)) &esp_sha256_update,
    (void (*)(void)) &esp_sha256_finish,
    (void (*)(void)) &esp_sha512_update,
    (void (*)(void)) &esp_sha512_finish,
    (void (*)(void)) &esp_sha,
    (void (*)(void)) &esp_tee_hmac_calculate,
    (void (*)(void)) &esp_random,
    (void (*)(void)) &esp_fill_random,
    (void (*)(void)) &esp_efuse_read_field_blob,
    (void (*)(void)) &esp_efuse_check_secure_version,
    (void (*)(void)) &efuse_hal_chip_revision,
    (void (*)(void)) &efuse_hal_get_disable_wafer_version_major,
    (void (*)(void)) &esp_efuse_get_flash_gpio_info,
//    (void (*)(void))&esp_flash_encryption_enabled,
};

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE
void (*const tee_test_service_table[])(void) = {
    NULL,
    (void (*)(void)) &esp_tee_service_add,
    (void (*)(void)) &esp_tee_service_sub,
    (void (*)(void)) &esp_tee_service_mul,
    (void (*)(void)) &esp_tee_service_div,
    (void (*)(void)) &tee_timer_init,
    (void (*)(void)) &esp_tee_secure_int_test,
    (void (*)(void)) &esp_tee_non_secure_int_test,
    (void (*)(void)) &esp_tee_test_int_count,
    (void (*)(void)) &tee_esp_efuse_reg_read,
};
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

    if (argc > ESP_TEE_MAX_INPUT_ARG) {
        tee_printf("Input arguments overflow! Receved %d, Permitted %d \n",
                   argc, ESP_TEE_MAX_INPUT_ARG);
        ret = -1;
        goto return_to_w1;
    }

    sid = va_arg(ap, uint32_t);
    argc--;

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE
    if (!(sid > TEE_TEST_SERVICE_BASE && sid < TEE_TEST_SERVICE_MAX) &&
            !(sid > TEE_SECURE_SERVICE_BASE && sid < TEE_SECURE_SERVICE_MAX)) {
        tee_printf("Invalid Service ID!!\n");
        ret = -1;
        va_end(ap);
        goto return_to_w1;
    }

    uint32_t sid_index = (sid > TEE_TEST_SERVICE_BASE) ? (sid % TEE_TEST_SERVICE_BASE)
                         : (sid % TEE_SECURE_SERVICE_BASE);

    if (sid > TEE_TEST_SERVICE_BASE) {
        fp_secure_service = (void *)tee_test_service_table[sid_index];
    } else {
        fp_secure_service = (void *)tee_secure_service_table[sid_index];
    }
#else
    if (!(sid > TEE_SECURE_SERVICE_BASE && sid < TEE_SECURE_SERVICE_MAX)) {
        tee_printf("Invalid Service ID!\n");
        ret = -1;
        va_end(ap);
        goto return_to_w1;
    }
    sid = sid % TEE_SECURE_SERVICE_BASE;
    fp_secure_service = (void *)tee_secure_service_table[sid];
#endif

//    tee_printf("%s %d argc %d Service ID: 0x%x Service address 0x%x\n",
//                __func__, __LINE__, argc, sid, (uint32_t)fp_secure_service);
//    tee_printf("WORLD register value: 0x%x\n",
//         READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG));

    for (int i = 0; (i < argc); i++) {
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
    r1 = r2 = 0;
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
