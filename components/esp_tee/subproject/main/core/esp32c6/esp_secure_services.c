/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdarg.h>
#include "riscv/rv_utils.h"
#include "esp_tee.h"
#include "esp_tee_test.h"

#define ESP_TEE_MAX_INPUT_ARG 10
#define MAX_SECURE_SERVICES 9

extern uint32_t w1_rtn;

void (*const tee_secure_service_table[])(void) = {
    NULL,
    (void (*)(void)) &esp_tee_service_add,
    (void (*)(void)) &esp_tee_service_sub,
    (void (*)(void)) &esp_tee_service_mul,
    (void (*)(void)) &esp_tee_service_div,
    (void (*)(void)) &tee_timer_init,
    (void (*)(void)) &esp_tee_secure_int_test,
    (void (*)(void)) &esp_tee_non_secure_int_test,
    (void (*)(void)) &esp_tee_test_int_count,
};

/**
 * @brief Entry point to the TEE binary during secure service call. It decipher the call and dispatch it
 *        to corresponding Secure Service API in secure world.
 */
int esp_tee_service_dispatcher(int argc, va_list ap)
{
    uint32_t sid, argv[10], *argp;
    void *fp_secure_service;

    int ret = -1;

    if (argc > ESP_TEE_MAX_INPUT_ARG) {
        tee_printf("Input arguments overflow! Receved %d, Permitted %d \n",
                   argc, ESP_TEE_MAX_INPUT_ARG);
        ret = -1;
        goto return_to_ns;
    }

    sid = va_arg(ap, uint32_t);
    argc--;

    if (sid >= TEE_TEST_SERVICE_MAX) {
        tee_printf("Invalid Service ID!!\n");
        ret = -1;
        va_end(ap);
        goto return_to_ns;
    }

    fp_secure_service = (void *)tee_secure_service_table[sid];

//    tee_printf("%s %d argc %d Service ID: 0x%x Service address 0x%x\n",
//                __func__, __LINE__, argc, sid, (uint32_t)fp_secure_service);
//    tee_printf("Privilege level %d\n", (int)RV_READ_CSR(0xc10));

    for (int i = 0; (i < argc); i++) {
        argv[i] = va_arg(ap, uint32_t);
    }
    argp = &argv[0];

    asm volatile(
        "addi t0, %1, 0 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a0, 0(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a1, 4(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a2, 8(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a3, 12(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a4, 16(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a5, 20(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a6, 24(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a7, 28(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "addi %3, %3, 32 \n\t" \
        "mv t2, sp \n\t" \
        "loop: \n\t" \
        "lw t1, 0(%3) \n\t" \
        "sw t1, 0(t2) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "addi t2, t2, 4 \n\t" \
        "addi %3, %3, 4 \n\t" \
        "bnez t0, loop \n\t" \

        "service_call: \n\t" \
        "mv t1, %2 \n\t" \
        "jalr 0(t1) \n\t" \
        "addi %0, a0, 0 \n\t" \
        : "=r"(ret)
        : "r"(argc), "r"(fp_secure_service), "r"(argp)
        : "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t4"
    );

return_to_ns:
    asm volatile("ecall\n");
    asm volatile("fence\n");
    return ret;
}
