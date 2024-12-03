/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"

#if CONFIG_IDF_TARGET_ESP32S3
extern int _tee_xt_lowint1(void);
extern void call_start_cpu1(void);
#elif CONFIG_IDF_TARGET_ESP32C6
extern int _tee_interrupt_handler(void);
extern uint32_t _u2m_switch(int argc, va_list ap);
#endif

extern uint32_t _iram_end;
extern uint32_t _instruction_reserved_end;
extern uint32_t _rodata_reserved_start;
extern uint32_t _rodata_reserved_end;

esp_tee_config_t esp_tee_app_config __attribute__((section(".tee_config"))) = {
    .magic_word = ESP_TEE_CONFIG_MAGIC_WORD,
    .api_major_version = ESP_TEE_API_MAJOR_VER,
    .api_minor_version = ESP_TEE_API_MINOR_VER,

    /* .world0_entry_addr and .world0_secure_int are NULL in the
       app binary, but will be written by the TEE before it loads the binary
    */

#if CONFIG_IDF_TARGET_ESP32S3
    .ns_int_handler = &_tee_xt_lowint1,
#elif CONFIG_IDF_TARGET_ESP32C6
    .ns_int_handler = &_tee_interrupt_handler,
    .ns_entry_addr = &_u2m_switch,
#endif
    .ns_iram_end = &_iram_end,
    .ns_irom_end = &_instruction_reserved_end,
    .ns_drom_start = &_rodata_reserved_start,
    .ns_drom_end = &_rodata_reserved_end,
#ifndef CONFIG_ESP_SYSTEM_SINGLE_CORE_MODE
    .ns_call_start_cpu1 = &call_start_cpu1,
#endif
};
