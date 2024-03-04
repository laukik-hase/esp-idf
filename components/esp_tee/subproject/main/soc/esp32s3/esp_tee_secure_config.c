/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "soc/world_controller_reg.h"
#include "soc/sensitive_reg.h"
#include "soc/system_reg.h"
#include "soc/efuse_reg.h"
#include "soc/soc.h"
#include "esp_tee.h"
#include "esp_tee_int.h"
#include "hal/cpu_ll.h"
#include "permc_ll.h"
#include "rom/cache.h"
#include "esp_flash_partitions.h"
#include "esp_tee_flash.h"

/* TEE IRAM end addresss */
#define SRAM_IRAM_TEE_END               (SOC_IRAM_LOW + CONFIG_ESP32S3_INSTRUCTION_CACHE_SIZE + CONFIG_SECURE_TEE_IRAM_SIZE)

#define FLASH_CACHE_PAGE_SIZE           (0x10000)

extern uint32_t _w0_lowint1_context_restore;
extern uint32_t _tee_vec_start;
extern uint32_t _w1_VectorTable_start;
extern uint32_t _w1_Vector_config_end;
extern uint32_t _tee_iram_end;
bool wc_boot_init = true;

extern void tee_protect_isr_source(int source);

/**
 * @brief Confgure World Controller to enable context switch between secure and non-secure world.
 *        Also, setup vector table for both worlds.
 */
void esp_tee_world_ctrl_config(uint32_t entry_addr)
{
    uint32_t cpu = esp_cpu_get_core_id();

    if (cpu == 0) {
        /* h2l switching: First switching to W1 during boot time. Entry point to IDF. */
        REG_WRITE(WCL_CORE_0_WORLD_PREPARE_REG, 1 << 1);
        REG_WRITE(WCL_CORE_0_WORLD_TRIGGER_ADDR_REG, entry_addr);
        REG_WRITE(WCL_CORE_0_WORLD_UPDATE_REG, 1);
    } else {
        /* h2l switching: First switching to W1 during boot time. Entry point to IDF. */
        REG_WRITE(WCL_CORE_1_WORLD_PREPARE_REG, 1 << 1);
        REG_WRITE(WCL_CORE_1_WORLD_TRIGGER_ADDR_REG, entry_addr);
        REG_WRITE(WCL_CORE_1_WORLD_UPDATE_REG, 1);
    }

    asm("memw");

    if (true == wc_boot_init) {

        uint32_t entry_check = 0;

        /* Enable clock for APP CPU, to configure the world controller for it.
         * Configuring the APP CPU to switch to W1 before continue to boot.
         */
        if (!REG_GET_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_CLKGATE_EN)) {
            REG_SET_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_CLKGATE_EN);
            REG_CLR_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_RUNSTALL);
            REG_SET_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_RESETING);
            REG_CLR_BIT(SYSTEM_CORE_1_CONTROL_0_REG, SYSTEM_CONTROL_CORE_1_RESETING);
        }

        /* Vector Base address configuration for Secure and Non-Secure World. */
        //Core0
        REG_SET_FIELD(SENSITIVE_CORE_0_VECBASE_OVERRIDE_0_REG, SENSITIVE_CORE_0_VECBASE_WORLD_MASK, 0);
        REG_SET_FIELD(SENSITIVE_CORE_0_VECBASE_OVERRIDE_1_REG, SENSITIVE_CORE_0_VECBASE_OVERRIDE_WORLD0_VALUE, ((uint32_t)&_tee_vec_start >> 10));
        REG_SET_FIELD(SENSITIVE_CORE_0_VECBASE_OVERRIDE_2_REG, SENSITIVE_CORE_0_VECBASE_OVERRIDE_WORLD1_VALUE, ((uint32_t)&_w1_VectorTable_start >> 10));
        REG_SET_FIELD(SENSITIVE_CORE_0_VECBASE_OVERRIDE_1_REG, SENSITIVE_CORE_0_VECBASE_OVERRIDE_SEL, 0b11);
        REG_SET_FIELD(SENSITIVE_CORE_0_VECBASE_OVERRIDE_LOCK_REG, SENSITIVE_CORE_0_VECBASE_OVERRIDE_LOCK, 1);
        //Core1
        REG_SET_FIELD(SENSITIVE_CORE_1_VECBASE_OVERRIDE_0_REG, SENSITIVE_CORE_1_VECBASE_WORLD_MASK, 0);
        REG_SET_FIELD(SENSITIVE_CORE_1_VECBASE_OVERRIDE_1_REG, SENSITIVE_CORE_1_VECBASE_OVERRIDE_WORLD0_VALUE, ((uint32_t)&_tee_vec_start >> 10));
        REG_SET_FIELD(SENSITIVE_CORE_1_VECBASE_OVERRIDE_2_REG, SENSITIVE_CORE_1_VECBASE_OVERRIDE_WORLD1_VALUE, ((uint32_t)&_w1_VectorTable_start >> 10));
        REG_SET_FIELD(SENSITIVE_CORE_1_VECBASE_OVERRIDE_1_REG, SENSITIVE_CORE_1_VECBASE_OVERRIDE_SEL, 0b11);
        REG_SET_FIELD(SENSITIVE_CORE_1_VECBASE_OVERRIDE_LOCK_REG, SENSITIVE_CORE_1_VECBASE_OVERRIDE_LOCK, 1);

        /* h2l switching: Core1 first switching to W1 during boot time. */

        /* Core 1 is initialized from core 0 startup routine.
         * Explicitly configure core 1 to execute in WORLD1
         */
        REG_SET_FIELD(WCL_CORE_1_WORLD_IRAM0_REG, WCL_CORE_1_WORLD_IRAM0, 0x2);
        REG_SET_FIELD(WCL_CORE_1_WORLD_DRAM0_PIF_REG, WCL_CORE_1_WORLD_DRAM0_PIF, 0x2);

        /* l2h switching: */
        //Core0
        REG_WRITE(WCL_CORE_0_MESSAGE_ADDR_REG, 0x50000000);
        REG_WRITE(WCL_CORE_0_MESSAGE_MAX_REG, 6);

        /* Entry point to W0 TEE image from W1 during secure service call. */
        REG_WRITE(WCL_CORE_0_ENTRY_13_ADDR_REG, (uint32_t) &_world0_entry);
        entry_check |= (1 << 13);

        /* Entry point to secure interrupt handler. */
        REG_WRITE(WCL_CORE_0_ENTRY_12_ADDR_REG, (uint32_t) &_W0_NMIExceptionVector);
        entry_check |= (1 << 12);

        /* Entry point to non-secure interrupt handler. */
        REG_WRITE(WCL_CORE_0_ENTRY_11_ADDR_REG, (uint32_t) &_w0_lowint1_context_restore);
        entry_check |= (1 << 11);

        REG_WRITE(WCL_CORE_0_ENTRY_CHECK_REG, entry_check);
        asm("memw");

        //Core1
        REG_WRITE(WCL_CORE_1_MESSAGE_ADDR_REG, 0x50000000);
        REG_WRITE(WCL_CORE_1_MESSAGE_MAX_REG, 6);

        /* Entry point to W0 TEE image from W1 during secure service call. */
        REG_WRITE(WCL_CORE_1_ENTRY_13_ADDR_REG, (uint32_t) &_world0_entry);
        entry_check = (1 << 13);

        /* Entry point to secure interrupt handler. */
        REG_WRITE(WCL_CORE_1_ENTRY_12_ADDR_REG, (uint32_t) &_W0_NMIExceptionVector);
        entry_check |= (1 << 12);

        /* Entry point to non-secure interrupt handler. */
        REG_WRITE(WCL_CORE_1_ENTRY_11_ADDR_REG, (uint32_t) &_w0_lowint1_context_restore);
        entry_check |= (1 << 11);

        REG_WRITE(WCL_CORE_1_ENTRY_CHECK_REG, entry_check);
        asm("memw");

        wc_boot_init = false;
    }
}

static void esp_tee_pms_irom_config(void)
{
    permc_ll_irom_set_perm(PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_irom_set_perm(PERMC_WORLD_1, PERMC_ACCESS_ALL);
}

static void esp_tee_pms_icache_config(void)
{
    permc_ll_icache_set_perm(PERMC_AREA_0, PERMC_WORLD_0, PERMC_ACCESS_R | PERMC_ACCESS_X);
    permc_ll_icache_set_perm(PERMC_AREA_1, PERMC_WORLD_0, PERMC_ACCESS_R | PERMC_ACCESS_X);

    permc_ll_icache_set_perm(PERMC_AREA_0, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_icache_set_perm(PERMC_AREA_1, PERMC_WORLD_1, PERMC_ACCESS_NONE);
}

static void esp_tee_pms_set_idram_split_line(void)
{
    // Main split line.
    // Get the IRAM end from the tee config structure
    permc_ll_sram_set_split_line((intptr_t)esp_tee_app_config.ns_iram_end);
}

static void esp_tee_pms_iram_config(void)
{
    // Set a split line at the Non secure world (WORLD1) esp_tee_app_config boundary
    // Once the TEE stores the correct address in the TEE config section of non secure world,
    // lock the write access to that region
    permc_ll_iram_set_split_line(PERMC_SPLIT_LINE_0, (intptr_t)&_w1_Vector_config_end);

    permc_ll_iram_set_split_line(PERMC_SPLIT_LINE_1, (intptr_t)(SRAM_IRAM_TEE_END));

    /*
     * AREA_0: Region between IRAM_START and SRAM_IRAM_TEE_END (W0: RX, W1: None)
     * AREA_1: Region between SRAM_IRAM_TEE_END and _w1_Vector_config_end  (W0: RX, W1: RX)
     *         This region contains the W1 vector table as well as pointer to TEE functions,
     *         these should not be modified after TEE has setup these entries
     * AREA_2: Region between _w1_Vector_config_end and IDSPLIT_LINE (W0: None, W1: RX)
     * AREA_3: Region between IDSPLIT_LINE and SRAM_END (W0: None, W1: None)
     */
    permc_ll_iram_set_perm(PERMC_AREA_0, PERMC_WORLD_0, PERMC_ACCESS_R | PERMC_ACCESS_X);
    permc_ll_iram_set_perm(PERMC_AREA_1, PERMC_WORLD_0, PERMC_ACCESS_R | PERMC_ACCESS_X);
    permc_ll_iram_set_perm(PERMC_AREA_2, PERMC_WORLD_0, PERMC_ACCESS_NONE);

    permc_ll_iram_set_perm(PERMC_AREA_0, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_iram_set_perm(PERMC_AREA_1, PERMC_WORLD_1, PERMC_ACCESS_R | PERMC_ACCESS_X);
    permc_ll_iram_set_perm(PERMC_AREA_2, PERMC_WORLD_1, PERMC_ACCESS_R | PERMC_ACCESS_X);

    /* PMS_3 corresponds to region after the main split line, i.e entire DRAM */
    permc_ll_iram_set_perm(PERMC_AREA_3, PERMC_WORLD_0, PERMC_ACCESS_NONE);
    permc_ll_iram_set_perm(PERMC_AREA_3, PERMC_WORLD_1, PERMC_ACCESS_NONE);
}

static void esp_tee_pms_dcache_config(void)
{
    permc_ll_dcache_set_perm(PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_dcache_set_perm(PERMC_WORLD_1, PERMC_ACCESS_NONE);
}

static void esp_tee_pms_dram_config(void)
{
    // DRAM is not required to be split further so set the DRAM split line at the I/D split line
    permc_ll_dram_set_split_line(PERMC_SPLIT_LINE_0, (intptr_t)esp_tee_app_config.ns_iram_end - SOC_I_D_OFFSET);
    permc_ll_dram_set_split_line(PERMC_SPLIT_LINE_1, (intptr_t)esp_tee_app_config.ns_iram_end - SOC_I_D_OFFSET);

    permc_ll_dram_set_perm(PERMC_AREA_1, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_dram_set_perm(PERMC_AREA_2, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_dram_set_perm(PERMC_AREA_3, PERMC_WORLD_0, PERMC_ACCESS_ALL);

    permc_ll_dram_set_perm(PERMC_AREA_1, PERMC_WORLD_1, PERMC_ACCESS_ALL);
    permc_ll_dram_set_perm(PERMC_AREA_2, PERMC_WORLD_1, PERMC_ACCESS_ALL);
    permc_ll_dram_set_perm(PERMC_AREA_3, PERMC_WORLD_1, PERMC_ACCESS_ALL);

    /* PMS_0 corresponds to region before the main split line, i.e entire IRAM */
    permc_ll_dram_set_perm(PERMC_AREA_0, PERMC_WORLD_0, PERMC_ACCESS_NONE);
    permc_ll_dram_set_perm(PERMC_AREA_0, PERMC_WORLD_1, PERMC_ACCESS_NONE);
}

/**
 * @brief Configure Permission Controller for SRAM to create the secure memory region for TEE execution.
 */
static void esp_tee_pms_ram_config(void)
{
    esp_tee_pms_irom_config();
    esp_tee_pms_icache_config();
    esp_tee_pms_set_idram_split_line();
    esp_tee_pms_iram_config();

    esp_tee_pms_dram_config();
    esp_tee_pms_dcache_config();
}

/**
 * @brief Configure Permission Controller for Peripheral address region to protect secure peripherals
 *        direct access from non-secure world.
 */
static void esp_tee_pms_pif_config(void)
{
    /** World Controller **/

    /* World Controller access protection from non-secure world(W1): (RW) */
    /* TBD: Currently World Controller register read permission is given
     * so that test cases can read the core's current world attribute.
     * Should be removed later.
     */
    /* PIF PMS configuration for World Controller: */
    {
        REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_WORLD_CONTROLLER, 0b10);
        REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_WORLD_CONTROLLER, 0b10);
    }

    /** Sensitive Register (PMS) **/

    /* PIF PMS configuration for PMS address space: */
    /* PMS PIF configuration is permissive.
     */
    {
        REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_SENSITIVE, 0b00);
        REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_SENSITIVE, 0b00);
    }

    /** Crypto Peripherals **/

    /* AES_BASE  : 0x6003a000 : Area3
     * SHA_BASE  : 0x6003b000 : Area3
     * RSA_BASE  : 0x6003c000 :  |
     * HMAC_BASE : 0x6003e000 :  |
     * DS_BASE   : 0x6003d000 :  |
     * Crypto peripherals address space is split into two regions - Area3(AES & HASH) and Area4(Remaining crypto peri).
     *
     * TBD: Currently only Area3(AES & HASH) is protected from World1. Later Area4 also will be protected from World1.
     */

    /* PIF PMS configuration for CryptoPeri : */
    {
        /* TBD: Once Region permissions are denied for entire CryptoPeri, this setting should be updated to 0b00. */
        REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_CRYPTO_PERI, 0b11);
        REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_CRYPTO_PERI, 0b11);
    }

    /* Region PMS configuration for CryptoPeri: */
    {
        /* Core0 World1 PMS configuration to disable Area3 access */

        /* Region configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_6_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_3,
                      (DR_REG_AES_BASE >> 2));
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_7_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_4,
                      (DR_REG_RSA_BASE >> 2));

        /* Region access configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_2_REG,
                      SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_WORLD_1_AREA_3, 0b00);

        /* Core1 World1 PMS configuration to disable Area3 access */

        /* Region configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_6_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_3,
                      (DR_REG_AES_BASE >> 2));
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_7_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_4,
                      (DR_REG_RSA_BASE >> 2));

        /* Region access configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_2_REG,
                      SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_WORLD_1_AREA_3, 0b00);
    }


    /** Crypto DMA **/
    /* Channel0 is reserved for Crypto DMA operation in secure world.
     * GDMA Channel address space:
     * Channel0  : (DR_REG_GDMA_BASE + 0x0) - (DR_REG_GDMA_BASE + 0xBC) : Area5
     * Channel1/4: (DR_REG_GDMA_BASE + 0xC0) - (0x6003_FFFF)            : Area6
     */

    /* PIF PMS configuration for CryptoDMA : */
    {
        /* Crypto DMA PMS configuration is permissive. Specific channels (Pair0/Channel0) reserved for secure world would be protected
         * by Region PMS configuration as describe in next section.
         * Note: This configuration could be skip because default PMS configuration is permissive.
         */
        REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_CRYPTO_DMA, 0b11);
        REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_CRYPTO_DMA, 0b11);
    }

    /* Region PMS configuration for CryptoDMA: */
    /* World1 Core0/1 access to Channel0 is disabled (Area5), and
     * World0 Core0/1 access to Channel1/4 is disabled (Area6).
     */
    {
        /* Core0 World1 PMS configuration to disable Area5 access */

        /* Region configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_5,
                      (DR_REG_GDMA_BASE >> 2));
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_9_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_6,
                      ((DR_REG_GDMA_BASE + 0xC0) >> 2));

        /* Region access configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_2_REG,
                      SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_WORLD_1_AREA_5, 0b00);


        /* Core1 World1 PMS configuration to disable Area5 access */

        /* Region configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_5,
                      (DR_REG_GDMA_BASE >> 2));
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_9_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_6,
                      ((DR_REG_GDMA_BASE + 0xC0) >> 2));

        /* Region access configuration: */
        REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_2_REG,
                      SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_WORLD_1_AREA_5, 0b00);
    }

    {
        /* Also need to restrict all non-secure DMA peripheral access to secure SRAM.
         * since IRAM is not accessible to DMA, only TEE data region access needs to be restricted.
         */
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_SPI2_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_SPI2_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_SPI3_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_SPI3_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_UHCI0_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_UHCI0_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_I2S0_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_I2S0_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_I2S1_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_I2S1_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_MAC_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_MAC_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_BACKUP_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_BACKUP_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_ADC_DAC_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_ADC_DAC_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_RMT_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_RMT_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_LCD_CAM_PMS_CONSTRAIN_0_REG, SENSITIVE_DMA_APBPERI_LCD_CAM_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_USB_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_USB_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_LC_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_LC_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
        REG_SET_FIELD(SENSITIVE_DMA_APBPERI_SDIO_PMS_CONSTRAIN_1_REG, SENSITIVE_DMA_APBPERI_SDIO_PMS_CONSTRAIN_SRAM_PMS_0, 0b00);
    }

    /** Interrupt Matrix **/

    /* PIF PMS configuration for World Controller: */
    {
        REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_INTERRUPT, 0b00);
        REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_8_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_INTERRUPT, 0b00);
    }

    /** RNG **/
    /* FIXME: Cannot protect RNG peripheral till IDF-7291 is fixed */
    /* PIF PMS configuration for RNG: */
    // {
    //     REG_SET_FIELD(SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_7_REG, SENSITIVE_CORE_0_PIF_PMS_CONSTRAIN_WORLD_1_PWR, 0b00);
    //     REG_SET_FIELD(SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_7_REG, SENSITIVE_CORE_1_PIF_PMS_CONSTRAIN_WORLD_1_PWR, 0b00);
    // }

    /* Efuse peripheral region protection. */
    /* FIXME: Cannot protect eFuse peripheral till IDF-7292 is fixed */
    /* Core0 Region PMS configuration for efuse Register address space. */
    // {
    //     REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_3_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_0,
    //                   (DR_REG_EFUSE_BASE >> 2));
    //     REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_4_REG, SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_ADDR_1,
    //                   ((EFUSE_DATE_REG+4) >> 2));

    //     /* Core0 World1 Area0 access restricted. */
    //     REG_SET_FIELD(SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_2_REG,
    //                   SENSITIVE_CORE_0_REGION_PMS_CONSTRAIN_WORLD_1_AREA_0, 0b00);

    //     REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_3_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_0,
    //                   (DR_REG_EFUSE_BASE >> 2));
    //     REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_4_REG, SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_ADDR_1,
    //                   ((EFUSE_DATE_REG+4) >> 2));

    //     /* Core1 World1 Area0 access restricted. */
    //     REG_SET_FIELD(SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_2_REG,
    //                   SENSITIVE_CORE_1_REGION_PMS_CONSTRAIN_WORLD_1_AREA_0, 0b00);
    // }

    tee_protect_isr_source(ETS_DMA_APBPERI_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE0_IRAM0_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE0_DRAM0_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE0_PIF_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE0_PIF_PMS_SIZE_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE1_IRAM0_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE1_DRAM0_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE1_PIF_PMS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CORE1_PIF_PMS_SIZE_INTR_SOURCE);
    tee_protect_isr_source(ETS_CACHE_CORE0_ACS_INTR_SOURCE);
    tee_protect_isr_source(ETS_CACHE_CORE1_ACS_INTR_SOURCE);
    tee_protect_isr_source(ETS_SPI_MEM_REJECT_CACHE_INTR_SOURCE);
    tee_protect_isr_source(ETS_AES_INTR_SOURCE);
    tee_protect_isr_source(ETS_SHA_INTR_SOURCE);
    /* TODO: IDF-7352- Disabling the RSA Interrupt source
     * protection; to be enabled when peripheral protection
     * is enabled
     */
    // tee_protect_isr_source(ETS_RSA_INTR_SOURCE);

}

static int get_tee_region_info(uint32_t *start_addr, uint32_t *size)
{
    esp_partition_info_t part_info = {0};

    int ret = esp_tee_flash_find_partition(PART_TYPE_TEE, PART_SUBTYPE_TEE_0, NULL, &part_info);
    if (ret == 0) {
        *start_addr = part_info.pos.offset;

        // Searching PART_SUBTYPE_DATA_TEE_SEC_ENCLAVE partition
        ret = esp_tee_flash_find_partition(PART_TYPE_DATA, PART_SUBTYPE_DATA_TEE_SEC_ENCLAVE, NULL, &part_info);

        // Searching PART_SUBTYPE_DATA_TEE_OTA partition
        // Assuming TEE 1 and TEE OTA data are co-dependent, no further checks required
        if (ret != 0) {
            ret = esp_tee_flash_find_partition(PART_TYPE_DATA, PART_SUBTYPE_DATA_TEE_OTA, NULL, &part_info);
        }

        if (ret == 0) {
            *size = (part_info.pos.offset + part_info.pos.size) - *start_addr;
        }
    }

    return ret;
}

IRAM_ATTR static void esp_tee_pms_flash_config(void)
{
    uint32_t tee_addr = UINT32_MAX, tee_size = UINT32_MAX;
    assert(!get_tee_region_info(&tee_addr, &tee_size));

    /* Invalidate Cache */
    uint32_t autoload = Cache_Suspend_DCache();
    Cache_WriteBack_All();
    Cache_Invalidate_DCache_All();
    Cache_Invalidate_ICache_All();

    /* Total addressable space is 1GB
     *
     * TEE must be placed right after the partition table
     */
    uint32_t remaining_size = 0x40000000 - (tee_addr + tee_size);

    uint32_t line0_start_addr = 0x0;
    uint32_t line1_start_addr = tee_addr;
    uint32_t line2_start_addr = tee_addr + tee_size;
    uint32_t line3_start_addr = tee_addr + tee_size + (remaining_size / 2);

    /* Configure cache */
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_0, line0_start_addr, tee_addr / FLASH_CACHE_PAGE_SIZE);
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_1, line1_start_addr, tee_size / FLASH_CACHE_PAGE_SIZE);
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_2, line2_start_addr, remaining_size / (2 * FLASH_CACHE_PAGE_SIZE));
    permc_ll_flash_cache_set_split_line(PERMC_SPLIT_LINE_3, line3_start_addr, remaining_size / (2 * FLASH_CACHE_PAGE_SIZE));

    /*
     * AREA_0: Region beginning from 0x0 to TEE start (contains bootloader and partition table) (W0: RWX, W1: None)
     * AREA_1: TEE binary region (W0: RWX, W1: None)
     * AREA_2: Rest of the flash (W0: RWX, W1: RWX)
     */
    permc_ll_flash_cache_set_perm(PERMC_AREA_0, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_1, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_2, PERMC_WORLD_0, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_3, PERMC_WORLD_0, PERMC_ACCESS_ALL);

    permc_ll_flash_cache_set_perm(PERMC_AREA_0, PERMC_WORLD_1, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_1, PERMC_WORLD_1, PERMC_ACCESS_NONE);
    permc_ll_flash_cache_set_perm(PERMC_AREA_2, PERMC_WORLD_1, PERMC_ACCESS_ALL);
    permc_ll_flash_cache_set_perm(PERMC_AREA_3, PERMC_WORLD_1, PERMC_ACCESS_ALL);

    /* Configure access to flash via SPI1.
     * Permissions are NOT world dependent
     *
     * TODO: IDF-7588
     *      Currently we are providing SPI1 access to bootloader because application
     *      accesses this regions at bootup. Fix it and then remove access from this region here!
     */
    permc_ll_flash_spi1_set_perm(PERMC_AREA_0, PERMC_ACCESS_ALL);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_NONE);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_2, PERMC_ACCESS_ALL);
    permc_ll_flash_spi1_set_perm(PERMC_AREA_3, PERMC_ACCESS_ALL);

    Cache_Resume_DCache(autoload);
}

IRAM_ATTR static void esp_tee_pms_cache_config(void)
{

    /* Configure the mode of instruction cache : cache size, cache line size. */
    extern void rom_config_instruction_cache_mode(uint32_t cfg_cache_size, uint8_t cfg_cache_ways, uint8_t cfg_cache_line_size);
    rom_config_instruction_cache_mode(CONFIG_ESP32S3_INSTRUCTION_CACHE_SIZE, CONFIG_ESP32S3_ICACHE_ASSOCIATED_WAYS, CONFIG_ESP32S3_INSTRUCTION_CACHE_LINE_SIZE);

    Cache_Suspend_DCache();

    extern void rom_config_data_cache_mode(uint32_t cfg_cache_size, uint8_t cfg_cache_ways, uint8_t cfg_cache_line_size);
    rom_config_data_cache_mode(CONFIG_ESP32S3_DATA_CACHE_SIZE, CONFIG_ESP32S3_DCACHE_ASSOCIATED_WAYS, CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE);

    Cache_Resume_DCache(0);
}

IRAM_ATTR void esp_tee_chip_app_init()
{
    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.s_entry_addr = &_world0_entry;
    esp_tee_app_config.s_int_handler = &_W0_NMIExceptionVector;
}

IRAM_ATTR void esp_tee_chip_sec_init(uint32_t ns_entry_addr)
{
    /* World Controller configuration for non-secure world. */
    esp_tee_world_ctrl_config(ns_entry_addr);

    /* PMS configuration for SRAM separation between worlds. */
    esp_tee_pms_ram_config();

    /* PMS configuration for Peripherals separation between worlds. */
    esp_tee_pms_pif_config();
}

IRAM_ATTR void esp_tee_chip_sec_flash_init(void)
{
    /* PMS configuration for flash access between worlds. */
    esp_tee_pms_flash_config();

    /* Configuring the cache size here as these registers are
     * protected from the application.
     */
    esp_tee_pms_cache_config();
}

IRAM_ATTR inline void esp_tee_ns_app_entry(uint32_t ns_entry_addr)
{
    typedef void (*entry_t)(void) __attribute__((noreturn));
    entry_t entry = ((entry_t) ns_entry_addr);

    /* Switch to non-secure world and launch App. */
    (*entry)();
}
