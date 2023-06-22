/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"

#if CONFIG_IDF_TARGET_ESP32S3
extern int _tee_xt_lowint1(void);
#elif CONFIG_IDF_TARGET_ESP32C6
uint32_t _tee_xt_lowint1;
#endif

extern uint32_t _iram_end;
void call_start_cpu1(void);

esp_tee_config_t esp_tee_app_config __attribute__((section(".tee_config"))) = {
    .magic_word = ESP_TEE_CONFIG_MAGIC_WORD,
    .api_major_version = ESP_TEE_API_MAJOR_VER,
    .api_minor_version = ESP_TEE_API_MINOR_VER,

    /* .world0_entry_addr and .world0_secure_int are NULL in the
       app binary, but will be written by the TEE before it loads the binary
    */

    .world1_xt_lowint1 = &_tee_xt_lowint1,
    .world1_iram_end = &_iram_end,
#ifndef CONFIG_ESP_SYSTEM_SINGLE_CORE_MODE
    .world1_call_start_cpu1 = &call_start_cpu1,
#endif
};
