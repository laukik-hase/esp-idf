/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "soc/world_controller_reg.h"
#include "soc/sensitive_reg.h"
#include "soc/system_reg.h"
#include "esp_tee.h"
#include "esp_tee_pms_int.h"
#include "esp_tee_int.h"
#include "hal/cpu_ll.h"
#include "permc_ll.h"

extern void tee_pms_violation_isr(void *args);

IRAM_ATTR const char *esp_tee_int_type_to_str(esp_tee_int_t int_type)
{
    switch (int_type) {
    case TEE_IRAM_INT:
        return "IRAM";
    case TEE_DRAM_INT:
        return "DRAM";
    case TEE_FLASH_ICACHE_INT:
        return "Flash Icache";
    case TEE_FLASH_DCACHE_INT:
        return "Flash Dcache";
    case TEE_RTC_INT:
        return "RTC";
    case TEE_PERIPH_INT:
        return "Peripheral";
    default:
        return "Invalid";
    }
}

IRAM_ATTR void esp_tee_enable_int(esp_tee_int_t int_type)
{
    switch (int_type) {
    case TEE_IRAM_INT:
        permc_ll_iram_enable_int(PERMC_CORE_0);
        break;
    case TEE_DRAM_INT:
        permc_ll_dram_enable_int(PERMC_CORE_0);
        break;
    case TEE_FLASH_ICACHE_INT:
        permc_ll_flash_icache_enable_int(PERMC_CORE_0);
        break;
    case TEE_FLASH_DCACHE_INT:
        permc_ll_flash_dcache_enable_int(PERMC_CORE_0);
        break;
    case TEE_RTC_INT:
    case TEE_PERIPH_INT:
        permc_ll_pif_enable_int(PERMC_CORE_0);
        break;
    default:
        break;
    }
}

IRAM_ATTR void esp_tee_clear_and_reenable_int(int core, esp_tee_int_t int_type)
{
    switch (int_type) {
    case TEE_IRAM_INT:
        permc_ll_iram_clear_int(core);
        permc_ll_iram_enable_int(core);
        break;
    case TEE_DRAM_INT:
        permc_ll_dram_clear_int(core);
        permc_ll_dram_enable_int(core);
        break;
    case TEE_FLASH_ICACHE_INT:
        permc_ll_flash_icache_clear_int(core);
        permc_ll_flash_icache_enable_int(core);
        break;
    case TEE_FLASH_DCACHE_INT:
        permc_ll_flash_dcache_clear_int(core);
        permc_ll_flash_dcache_enable_int(core);
        break;
    case TEE_RTC_INT:
    case TEE_PERIPH_INT:
        permc_ll_pif_clear_int(core);
        permc_ll_pif_enable_int(core);
        break;
    default:
        break;
    }
}

IRAM_ATTR esp_tee_int_t esp_tee_get_int_status(int core)
{
    esp_tee_int_t int_status = 0;

    if (permc_ll_iram_get_int_status(core)) {
        int_status = TEE_IRAM_INT;
    } else if (permc_ll_dram_get_int_status(core)) {
        int_status = TEE_DRAM_INT;
    } else if (permc_ll_flash_icache_get_int_status(core)) {
        int_status = TEE_FLASH_ICACHE_INT;
    } else if  (permc_ll_flash_dcache_get_int_status(core)) {
        int_status = TEE_FLASH_DCACHE_INT;
    } else if (permc_ll_pif_get_int_status(core)) {
        uint32_t addr = permc_ll_pif_get_fault_addr(core);
        if (addr >= SOC_RTC_IRAM_LOW && addr < SOC_RTC_IRAM_HIGH) {
            int_status = TEE_RTC_INT;
        } else {
            int_status = TEE_PERIPH_INT;
        }
    }

    return int_status;
}

IRAM_ATTR uint32_t esp_tee_get_fault_addr(int core, esp_tee_int_t int_type)
{
    switch (int_type) {
    case TEE_IRAM_INT:
        return permc_ll_iram_get_fault_addr(core);
    case TEE_DRAM_INT:
        return permc_ll_dram_get_fault_addr(core);
    case TEE_FLASH_ICACHE_INT:
        return permc_ll_flash_icache_get_fault_addr(core);
    case TEE_FLASH_DCACHE_INT:
        return permc_ll_flash_dcache_get_fault_addr(core);
    case TEE_RTC_INT:
    case TEE_PERIPH_INT:
        return permc_ll_pif_get_fault_addr(core);
    default:
        return 0xFFFFFFFF;
    }
}

IRAM_ATTR void esp_tee_pms_sram_int_enable(int core)
{
    struct vector_desc_t iram_vd = { 0, NULL, NULL, NULL};

    iram_vd.source = permc_ll_iram_get_int_source_num(core);
    iram_vd.isr = tee_pms_violation_isr;

    permc_ll_iram_enable_int(core);
    esp_tee_int_register((void *)&iram_vd);

    struct vector_desc_t dram_vd = { 0, NULL, NULL, NULL};

    dram_vd.source = permc_ll_dram_get_int_source_num(core);
    dram_vd.isr = tee_pms_violation_isr;

    permc_ll_dram_enable_int(core);
    esp_tee_int_register((void *)&dram_vd);
}

IRAM_ATTR void esp_tee_pms_pif_int_enable(int core)
{
    struct vector_desc_t pif_vd = { 0, NULL, NULL, NULL};

    pif_vd.source = permc_ll_pif_get_int_source_num(core);
    pif_vd.isr = tee_pms_violation_isr;

    permc_ll_pif_enable_int(core);
    esp_tee_int_register((void *)&pif_vd);
}

IRAM_ATTR void esp_tee_pms_flash_int_enable(int core)
{
    struct vector_desc_t flash_cache_vd = { 0, NULL, NULL, NULL };

    flash_cache_vd.source = permc_ll_flash_cache_get_int_source_num(core);
    flash_cache_vd.isr = tee_pms_violation_isr;

    permc_ll_flash_icache_enable_int(core);
    permc_ll_flash_dcache_enable_int(core);

    esp_tee_int_register((void *)&flash_cache_vd);

    struct vector_desc_t flash_spi1_vd = { 0, NULL, NULL, NULL };
    flash_spi1_vd.source = ETS_SPI_MEM_REJECT_CACHE_INTR_SOURCE;
    flash_spi1_vd.isr = tee_pms_violation_isr;

    esp_tee_int_register((void *)&flash_spi1_vd);

    /*
     * TODO: IDF-7588
     *      We are protecting the SPI1 access to secure flash region here
     *      after the application is done initializing the flash and done reading the image headers,etc
     */
    permc_ll_flash_spi1_set_perm(PERMC_AREA_0, PERMC_ACCESS_NONE);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_NONE);
}
