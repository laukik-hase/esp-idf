/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TEE_IRAM_INT = 1,
    TEE_DRAM_INT,
    TEE_RTC_INT,
    TEE_FLASH_ICACHE_INT,
    TEE_FLASH_DCACHE_INT,
    TEE_PERIPH_INT,
} esp_tee_int_t;

const char *esp_tee_int_type_to_str(esp_tee_int_t int_type);

void esp_tee_enable_int(esp_tee_int_t int_type);

void esp_tee_clear_and_reenable_int(int core, esp_tee_int_t int_type);

esp_tee_int_t esp_tee_get_int_status(int core);

uint32_t esp_tee_get_fault_addr(int core, esp_tee_int_t int_type);

void esp_tee_pms_sram_int_enable(int core);

void esp_tee_pms_pif_int_enable(int core);

void esp_tee_pms_flash_int_enable(int core);

#ifdef __cplusplus
}
#endif
