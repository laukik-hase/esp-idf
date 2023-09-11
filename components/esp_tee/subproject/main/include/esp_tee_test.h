/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_tee.h"

uint32_t __attribute__((__noinline__)) esp_tee_service_add (uint32_t a, uint32_t b);
uint32_t __attribute__((__noinline__)) esp_tee_service_sub (uint32_t a, uint32_t b);
uint32_t __attribute__((__noinline__)) esp_tee_service_div (uint32_t a, uint32_t b);
uint32_t __attribute__((__noinline__)) esp_tee_service_mul (uint32_t a, uint32_t b);

int esp_tee_secure_int_test(void);
int esp_tee_non_secure_int_test(volatile uint32_t* volatile ns_int_count);
int esp_tee_test_int_count(uint32_t *secure_int_count);

int esp_aes_block_operation(int mode, const void *input, void *output);

uint32_t tee_esp_efuse_reg_read(uint32_t reg);

int esp_tee_test_store_prohibited(uint32_t type);
int esp_tee_test_illegal_instr(void);
int esp_tee_test_instr_fetch_prohibited(uint32_t type);

#ifdef __cplusplus
}
#endif
