/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "xtensa/hal.h"
#include "esp_tee.h"
#include "heap/multi_heap.h"
#include "rom/cache.h"

/* Secure world memory map symbols. */
extern uint32_t _tee_stack;
extern uint32_t _tee_heap_start;
extern uint32_t _tee_heap_end;
extern uint32_t _tee_bss_start;
extern uint32_t _tee_bss_end;

#define TEE_HEAP_SIZE (((uint32_t)&_tee_heap_end - (uint32_t)&_tee_heap_start) + 1)

static const char *TAG = "esp_tee_init";

/**
 * @brief  Configure TEE binary addresses in interfcae object 'esp_tee_app_config',
 *         that the app will use to interface with TEE.
 */
static void tee_init_app_config(void)
{
    /* TODO: these compatibility checks should be integrated with the bootloader
       to provide a fallback path
       IDF-??? */
    if (esp_tee_app_config.magic_word != ESP_TEE_CONFIG_MAGIC_WORD) {
        ESP_LOGE(TAG, "App does not contain a TEE configuration structure!");
        while (1) {} /* WDT will reset us */
    }

    if (esp_tee_app_config.api_major_version != ESP_TEE_API_MAJOR_VER) {
        ESP_LOGE(TAG, "App TEE version %d incompatible with TEE version %d",
                 esp_tee_app_config.api_major_version, ESP_TEE_API_MAJOR_VER);
        while (1) {}
    }

    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.world0_entry_addr = &_world0_entry;
    esp_tee_app_config.world0_secure_int = &_W0_NMIExceptionVector;
    /* Set the TEE minor version so the app can determine if all features are available at runtime */
    esp_tee_app_config.api_minor_version = ESP_TEE_API_MINOR_VER;
}

/**
 * @brief TEE initialization function called by bootloader at boot time.
 *        Performs secure world initialization before switching to non-secure world.
 */
void esp_tee_init(uint32_t w1_entry_addr)
{
    typedef void (*entry_t)(void) __attribute__((noreturn));
    entry_t entry = ((entry_t) w1_entry_addr);
    uint32_t btld_sp;

    /* Clear BSS */
    memset(&_tee_bss_start, 0, (&_tee_bss_end - &_tee_bss_start) * sizeof(_tee_bss_start));

    /* TEE compatibility check and App config data initialization. */
    tee_init_app_config();

    /* Take backup of bootloader stack. */
    asm volatile("mov %0, sp" : "=r" (btld_sp));

    /* Switch to secure world stack. */
    asm volatile("mov sp, %0" :: "r" ((uint32_t)&_tee_stack));

    /* World Controller configuration for non-secure world. */
    esp_tee_world_ctrl_config(w1_entry_addr);

    /* PMS configuration for SRAM separation between worlds. */
    esp_tee_pms_ram_config();

    /* PMS configuration for flash access between worlds. */
    esp_tee_pms_flash_config();

    /* PMS configuration for Peripherals separation between worlds. */
    esp_tee_pms_pif_config();

    /* TEE Secure World heap initialization. */
    int ret = tee_heap_register(((void *)&_tee_heap_start), TEE_HEAP_SIZE);
    assert(ret != -1);

    /* Switch back to bootloader stack. */
    asm volatile("mov sp, %0" :: "r" (btld_sp));

    /* Spill live register from secure world context before
     * switching to non-secure world.
     */
    xthal_window_spill();

    ESP_LOGI(TAG, "New heap initialized - At %p | Size: %d B", ((void *)&_tee_heap_start), TEE_HEAP_SIZE);

    /* Configuring the cache size here as these registers are protected from the application */

    /* Configure the mode of instruction cache : cache size, cache line size. */
    extern void rom_config_instruction_cache_mode(uint32_t cfg_cache_size, uint8_t cfg_cache_ways, uint8_t cfg_cache_line_size);
    rom_config_instruction_cache_mode(CONFIG_ESP32S3_INSTRUCTION_CACHE_SIZE, CONFIG_ESP32S3_ICACHE_ASSOCIATED_WAYS, CONFIG_ESP32S3_INSTRUCTION_CACHE_LINE_SIZE);

    Cache_Suspend_DCache();

    extern void rom_config_data_cache_mode(uint32_t cfg_cache_size, uint8_t cfg_cache_ways, uint8_t cfg_cache_line_size);
    rom_config_data_cache_mode(CONFIG_ESP32S3_DATA_CACHE_SIZE, CONFIG_ESP32S3_DCACHE_ASSOCIATED_WAYS, CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE);

    Cache_Resume_DCache(0);

    /* Switch to non-secure world and launch App. */
    (*entry)();
}
