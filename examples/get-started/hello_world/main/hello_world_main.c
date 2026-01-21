/*
 * SPDX-FileCopyrightText: 2010-2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: CC0-1.0
 */

#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_intr_alloc.h"

#include "hal/cache_ll.h"
#include "hal/cache_hal.h"

#include "permc_ll.h"

static const char *TAG = "hello_world";

#define print_safe(format, ...) esp_rom_printf(DRAM_STR(format), ##__VA_ARGS__)

static IRAM_ATTR void pms_flash_isr_cache(void *arg)
{
    print_safe("[Cache] Fault addr: 0x%08lx", REG_READ(SYSCON_SPI_MEM_REJECT_ADDR_REG));
    abort();
}

static IRAM_ATTR void pms_flash_isr_spi1(void *arg)
{
    print_safe("[SPI1] Fault addr: 0x%08lx", REG_READ(SYSCON_SPI_MEM_REJECT_ADDR_REG));
    abort();
}

static IRAM_ATTR void pms_flash_intr_cfg(void)
{
    ESP_ERROR_CHECK(esp_intr_alloc(ETS_CACHE_CORE0_ACS_INTR_SOURCE, ESP_INTR_FLAG_IRAM, &pms_flash_isr_cache, NULL, NULL));
    ESP_ERROR_CHECK(esp_intr_alloc(ETS_SPI_MEM_REJECT_CACHE_INTR_SOURCE, ESP_INTR_FLAG_IRAM, &pms_flash_isr_spi1, NULL, NULL));

    permc_ll_flash_icache_enable_int(0);
    permc_ll_flash_dcache_enable_int(0);
}

static IRAM_ATTR void test_pms_flash_violation(const esp_partition_t *part, const uint32_t data)
{
    uint32_t before_erase = 0, after_erase = 0, after_write = 0;
    if (part == NULL) {
        ESP_LOGE(TAG, "Partition not found!");
        abort();
    } else {
        ESP_ERROR_CHECK(esp_partition_read(part, 4, &before_erase, sizeof(before_erase)));
        ESP_LOGI(TAG, "Before erase: 0x%08lx", before_erase);

        ESP_ERROR_CHECK(esp_partition_erase_range(part, 0x00, 0x1000));
        ESP_LOGI(TAG, "Erased partition");

        ESP_ERROR_CHECK(esp_partition_read(part, 4, &after_erase, sizeof(after_erase)));
        ESP_LOGI(TAG, "After erase: 0x%08lx", after_erase);

        ESP_ERROR_CHECK(esp_partition_write(part, 4, &data, sizeof(data)));
        ESP_LOGI(TAG, "Wrote partition");

        ESP_ERROR_CHECK(esp_partition_read(part, 4, &after_write, sizeof(after_write)));
        ESP_LOGI(TAG, "After write: 0x%08lx", after_write);
    }
}

static IRAM_ATTR void test_pms_flash_cfg(void)
{
    const esp_partition_t *p_data = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL);
    const esp_partition_t *p_app = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (p_data == NULL || p_app == NULL) {
        ESP_LOGE(TAG, "Partition not found!");
        abort();
    }

    uint32_t init_write = 0xDEADBEEF;
    ESP_ERROR_CHECK(esp_partition_write(p_data, 4, &init_write, sizeof(init_write)));
    ESP_LOGI(TAG, "Initialized partition with write");

    uint32_t line0_addr = 0x00;
    uint32_t line1_addr = p_data->address;
    uint32_t line2_addr = p_app->address;
    uint32_t line3_addr = p_app->address + p_app->size;

    uint32_t regn0_size = p_data->address / SOC_MMU_PAGE_SIZE;
    uint32_t regn1_size = p_data->size / SOC_MMU_PAGE_SIZE;
    uint32_t regn2_size = p_app->size / SOC_MMU_PAGE_SIZE;
    uint32_t regn3_size = (0x40000000 - line3_addr) / SOC_MMU_PAGE_SIZE; // Total addressable space is 1GB

    cache_hal_suspend(CACHE_LL_LEVEL_EXT_MEM, CACHE_TYPE_ALL);

    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_0, line0_addr, regn0_size);
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_1, line1_addr, regn1_size);
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_2, line2_addr, regn2_size);
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_3, line3_addr, regn3_size);

    permc_ll_flash_cache_set_perm(PERMC_AREA_0, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_flash_cache_set_perm(PERMC_AREA_1, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_flash_cache_set_perm(PERMC_AREA_2, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_flash_cache_set_perm(PERMC_AREA_3, PERMC_WORLD_1, PERMC_ACCESS_NONE);

    permc_ll_flash_cache_set_perm(PERMC_AREA_0, PERMC_WORLD_0, PERMC_ACCESS_NONE);
    permc_ll_flash_cache_set_perm(PERMC_AREA_1, PERMC_WORLD_0, PERMC_ACCESS_R);
    permc_ll_flash_cache_set_perm(PERMC_AREA_2, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_3, PERMC_WORLD_0, PERMC_ACCESS_NONE);

    permc_ll_flash_spi1_set_perm(PERMC_AREA_0, PERMC_ACCESS_R);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_R);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_2, PERMC_ACCESS_R);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_3, PERMC_ACCESS_R);

    cache_hal_resume(CACHE_LL_LEVEL_EXT_MEM, CACHE_TYPE_ALL);

    for (int i = 0; i < 4; i++) {
        ESP_LOGI(TAG, "[%d] Addr: 0x%08lx | Size: 0x%08lx | Attr: 0x%08lx", i,
            REG_READ(SYSCON_FLASH_ACE0_ADDR_REG + i * 4),
            REG_READ(SYSCON_FLASH_ACE0_SIZE_REG + i * 4),
            REG_READ(SYSCON_FLASH_ACE0_ATTR_REG + i * 4));
    }

    pms_flash_intr_cfg();

    // NOTE: Will generate the PMS violation interrupt for SPI1 and abort

    // Try writing to Area1 over SPI1
    test_pms_flash_violation(p_data, 0xBABACECA); // Try writing to the NVS partition

    // Try reading from Area2 over SPI1
    // esp_flash_read(NULL, buf, p_app->address, sizeof(buf));
    // ESP_LOGE(TAG, "PMS violation interrupt failed to trigger!");

    ESP_LOGE(TAG, "PMS violation interrupt failed to trigger!");
}

void app_main(void)
{
    printf("Hello world!\n");
    test_pms_flash_cfg();
}
