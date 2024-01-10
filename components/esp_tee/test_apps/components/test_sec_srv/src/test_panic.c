/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include "esp_tee_test.h"
#include "esp_log.h"

#define RND_VAL     (0xA5A5A5A5)

extern int _tee_vec_start;
extern int _tee_vec_end;
extern int _tee_iram_start;
extern int _tee_iram_end;
extern int _tee_dram_start;

static const char *TAG = "esp_tee_test_panic";

int _ss_esp_tee_test_store_prohibited(uint32_t type)
{
    uint32_t *test_addr;

    switch(type) {
        case 0: //Reserved memory area.
            test_addr = (uint32_t *)((uint32_t)(&_tee_vec_start) - 0x4004);
            ESP_LOGD(TAG, "TEE IRAM: Write operation | Address: %p\n", test_addr);
            *test_addr = RND_VAL;
            break;

        case 1: //TEE text area.
            test_addr = (uint32_t *)((uint32_t)(&_tee_iram_start) - 0x04);
            ESP_LOGD(TAG, "TEE IRAM: Write operation | Address: %p\n", test_addr);
            *test_addr = RND_VAL;
            break;

        case 2: //Illegal memory area.
            test_addr = (uint32_t *)((uint32_t)(0x1));
            ESP_LOGD(TAG, "TEE IRAM: Write operation | Address: %p\n", test_addr);
            *test_addr = RND_VAL;
            break;
        default:
            ESP_LOGD(TAG, "Invalid option!\n");
        }

    return 1;
}

int _ss_esp_tee_test_illegal_instr(void)
{
#if CONFIG_IDF_TARGET_ARCH_XTENSA
    __asm__ __volatile__("ill");
#elif CONFIG_IDF_TARGET_ARCH_RISCV
    __asm__ __volatile__("unimp");
#endif

    return 1;
}

static void foo_d(void)
{
    for (int i = 0; i < 16; i++) {
        __asm__ __volatile__("NOP");
    }
}


int _ss_esp_tee_test_instr_fetch_prohibited(uint32_t type)
{
    typedef void (*func_ptr)(void);
    volatile func_ptr fptr;
    uint8_t s_dram_buf[256];

    switch(type) {
        case 0: //Stack memory area.
            memcpy(&s_dram_buf, &foo_d, sizeof(s_dram_buf));
            fptr = (void(*)(void))&s_dram_buf;
            ESP_LOGD(TAG, "DRAM: Execute operation | Address: %p\n", &s_dram_buf);
            fptr();
            break;

        case 1: //Heap memory area.
            uint8_t *instr = calloc(256, sizeof(uint8_t));
            if (instr == NULL) {
                ESP_LOGD(TAG, "Memory allocation failed!");
                return 0;
            }
            memcpy(instr, &foo_d, 256);
            fptr = (void(*)(void))instr;
            ESP_LOGD(TAG, "DRAM: Execute operation | Address: %p\n", instr);
            fptr();
            break;

        case 2: //Illegal memory area.
            fptr = (void(*)(void))0x4;
            ESP_LOGD(TAG, "DRAM: Execute operation | Address: 0x4\n");
            fptr();
            break;
    }

    return 1;
}
