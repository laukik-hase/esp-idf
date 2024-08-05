/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "multi_heap.h"
#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
#include "xtensa/hal.h"
#include "xt_instr_macros.h"
#else
#include "riscv/rv_utils.h"
#endif

#include "esp_rom_sys.h"
#include "esp_tee_brownout.h"
#include "esp_tee_flash.h"
#include "bootloader_utility_tee.h"

#if __has_include("esp_app_desc.h")
#define WITH_APP_IMAGE_INFO
#include "esp_app_desc.h"
#endif

/* Secure world memory map symbols. */
extern uint32_t _tee_stack;
extern uint32_t _tee_intr_stack_bottom;
extern uint32_t _tee_heap_start;
extern uint32_t _tee_heap_end;
extern uint32_t _tee_bss_start;
extern uint32_t _tee_bss_end;

#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
typedef struct {
    uint32_t btld_sp;
    uint32_t btld_ps;
    uint32_t btld_winbase;
    uint32_t btld_winstart;
} esp_tee_ctx_t;
#endif

#define TEE_HEAP_SIZE (((uint32_t)&_tee_heap_end - (uint32_t)&_tee_heap_start) + 1)

static const char *TAG = "esp_tee_init";

/**
 * @brief  Configure TEE binary addresses in interfcae object 'esp_tee_app_config',
 *         that the app will use to interface with TEE.
 *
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
    esp_tee_chip_app_init();

    /* Set the TEE minor version so the app can determine if all features are available at runtime */
    esp_tee_app_config.api_minor_version = ESP_TEE_API_MINOR_VER;
}

/**
 * @brief Print the TEE application info
 *
 */
static void tee_print_app_info(void)
{
#ifdef WITH_APP_IMAGE_INFO
    const esp_app_desc_t *app_desc = esp_app_get_description();
    ESP_LOGI(TAG, "TEE information:");
    ESP_LOGI(TAG, "Project name:     %s", app_desc->project_name);
    ESP_LOGI(TAG, "App version:      %s", app_desc->version);
#ifdef CONFIG_BOOTLOADER_APP_SECURE_VERSION
    ESP_LOGI(TAG, "Secure version:   %d", app_desc->secure_version);
#endif
    ESP_LOGI(TAG, "Compile time:     %s %s", app_desc->date, app_desc->time);

    char buf[17];
    /* NOTE: This below log produces a warning print from idf.py monitor
     * as it tries to matches the SHA256 of the TEE binary with the non-secure's app
     */
    esp_app_get_elf_sha256(buf, sizeof(buf));
    ESP_LOGI(TAG, "ELF file SHA256:  %s...", buf);
    ESP_LOGI(TAG, "ESP-IDF:          %s", app_desc->idf_ver);
#endif
}

/**
 * @brief  Mark the current TEE image as valid and cancelling rollback
 *
 */
static void tee_mark_app_and_valid_cancel_rollback(void)
{
    esp_partition_info_t tee_ota_info;
    int ret = esp_tee_flash_find_partition(PART_TYPE_DATA, PART_SUBTYPE_DATA_TEE_OTA, NULL, &tee_ota_info);
    if (ret != 0) {
        ESP_LOGD(TAG, "No TEE OTA data partition found");
        return;
    }

    const esp_partition_pos_t tee_ota_pos = tee_ota_info.pos;
    esp_err_t err = bootloader_utility_tee_mark_app_valid_and_cancel_rollback(&tee_ota_pos);
    if (err != ESP_OK) {
        if (err == ESP_ERR_INVALID_STATE) {
            /* NOTE: App already marked valid or is in undefined state */
            return;
        }
        ESP_LOGE(TAG, "Failed to cancel rollback (0x%08x)", err);
        esp_rom_software_reset_system();
    }

    ESP_LOGW(TAG, "Rollback succeeded, erasing the passive TEE partition...");
    uint8_t tee_next_part = bootloader_utility_tee_get_next_update_partition(&tee_ota_pos);
    esp_partition_info_t tee_next_part_info;

    ret = esp_tee_flash_find_partition(PART_TYPE_TEE, tee_next_part, NULL, &tee_next_part_info);
    ret |= esp_tee_flash_erase_range(tee_next_part_info.pos.offset, tee_next_part_info.pos.size);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to find/erase the passive TEE partition!");
        return;
    }
}

void __attribute__ ((noreturn)) esp_tee_init(uint32_t ns_entry_addr, uint32_t ns_drom_addr, uint8_t tee_boot_part)
{
    /* Clear BSS */
    memset(&_tee_bss_start, 0, (&_tee_bss_end - &_tee_bss_start) * sizeof(_tee_bss_start));

#ifdef CONFIG_IDF_TARGET_ARCH_RISCV
    uint32_t btld_sp;
#else
    /* We need some registers to be stored while switching the stack, here
     * we are using end of TEE interrupt stack as the region for that purpose.
     * This is short lived memory usage and during initialization step only.
     * There is almost no chance of a interrupt being fired during this routine,
     * so the bottom end of the TEE interrupt stack should be a safe option.
     */
    esp_tee_ctx_t *ctx = (esp_tee_ctx_t *) ((uint32_t) &_tee_intr_stack_bottom);
#endif

    /* TEE compatibility check and App config data initialization. */
    tee_init_app_config();

#ifdef CONFIG_IDF_TARGET_ARCH_RISCV
    /* Take backup of bootloader stack. */
    asm volatile("mv %0, sp" : "=r" (btld_sp));

    /* Switch to secure world stack. */
    asm volatile("mv sp, %0" :: "r" ((uint32_t)&_tee_stack));

#else
    /* We have to spill all the windows to the stack first as the new stack pointer
     * represents a clean new environment. */
    xthal_window_spill();
    /* Take backup of current register context */
    asm volatile("mov %0, sp \n"         \
                 "rsr.ps %1 \n"          \
                 "rsr.windowbase %2 \n"  \
                 "rsr.windowstart %3 \n" \
                 : "=r" (ctx->btld_sp),
                   "=r" (ctx->btld_ps),
                   "=r" (ctx->btld_winbase),
                   "=r" (ctx->btld_winstart) :);

    /* Switch to secure world stack */
    SET_STACK((uint32_t) &_tee_stack);
#endif

    /* TEE Secure World heap initialization. */
    assert(tee_heap_register(((void *)&_tee_heap_start), TEE_HEAP_SIZE) == 0);

    /* NOTE: For setting the flash PMS regional boundaries (the start address and the total size),
     * we need to find the TEE partitions. The API `esp_tee_flash_find_partition` uses a
     * dynamically allocated linked list to store the partition table entries.
     * Thus, the TEE heap needs to be registered before setting the flash PMS config.
     */
    /* SoC specific secure initialization for flash and cache */
    esp_tee_chip_sec_flash_init();

    /* SoC specific secure initialization. */
    esp_tee_chip_sec_init(ns_entry_addr);

#if CONFIG_IDF_TARGET_ESP32C6
    /* Brownout detection initialization */
    esp_tee_brownout_init();
#endif

    /* Switch back to bootloader stack. */
#ifdef CONFIG_IDF_TARGET_ARCH_RISCV
    asm volatile("mv sp, %0" :: "r" (btld_sp));
#else
    /* Spill live register from secure world context before
     * switching to non-secure world.
     */
    xthal_window_spill();

    /* Disable window overflow exception before restoring window registers */
    const uint32_t ps_woe = ctx->btld_ps & ~(PS_WOE_MASK);
    asm volatile ("wsr.ps %0 \n"          \
                  "rsync \n"              \
                  "wsr.windowbase %1 \n"  \
                  "rsync \n"              \
                  "wsr.windowstart %2 \n" \
                  "rsync \n"              \
                  "mov sp, %3 \n"         \
                  "wsr.ps %4 \n"          \
                  "rsync \n"              \
                  :: "r"(ps_woe),
                  "r"(ctx->btld_winbase),
                  "r"(ctx->btld_winstart),
                  "r"(ctx->btld_sp),
                  "r"(ctx->btld_ps));
#endif

    ESP_LOGI(TAG, "New heap initialized - At %p | Size: %d B", ((void *)&_tee_heap_start), TEE_HEAP_SIZE);

    /* Setting up the permissible flash operation address range */
    assert(esp_tee_flash_setup_prot_ctx(tee_boot_part) == ESP_OK);

    /* Setting up the running non-secure app partition as per the address provided by the bootloader */
    assert(esp_tee_flash_set_running_ns_partition(ns_drom_addr) == ESP_OK);

    tee_print_app_info();

    /* NOTE: As image rollback is mandatorily enabled for TEE OTA,
     * the most optimum checkpoint to mark the current app valid and
     * cancel rollback is right before the TEE ends and is about to
     * pass control to the non-secure app (see below).
     */
    tee_mark_app_and_valid_cancel_rollback();

    /* Switch to non-secure world and launch App. */
    esp_tee_ns_app_entry(ns_entry_addr);

    /* App entry function should not return here. */
    while (1) {} /* WDT will reset us */
}
