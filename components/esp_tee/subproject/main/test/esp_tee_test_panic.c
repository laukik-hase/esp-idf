/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee_test.h"

int esp_tee_test_store_prohibited(void)
{
    *(int *) 0x1 = 0;

    return 0;
}

int esp_tee_test_illegal_instr(void)
{
#if __XTENSA__
    __asm__ __volatile__("ill");
#elif __riscv
    __asm__ __volatile__("unimp");
#endif

    return 0;
}

int esp_tee_test_instr_fetch_prohibited(void)
{
    typedef void (*fptr_t)(void);
    volatile fptr_t fptr = (fptr_t) 0x4;
    fptr();

    return 0;
}
