/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include "sdkconfig.h"

/* Declarations used inside TEE binary, only */

#if CONFIG_IDF_TARGET_ESP32S3
#define portNUM_PROCESSORS (2)
#elif CONFIG_IDF_TARGET_ESP32C6
#define portNUM_PROCESSORS (1)
#endif
#define configNUM_CORES    (portNUM_PROCESSORS)
#define TEE_SECURE_INUM    (14)

#define ESP_TEE_M2U_SWITCH_MAGIC  0xfedef

#define ALIGN_UP_TO_MMU_PAGE_SIZE(addr)      (((addr) + (SOC_MMU_PAGE_SIZE) - 1) & ~((SOC_MMU_PAGE_SIZE) - 1))
#define ALIGN_DOWN_TO_MMU_PAGE_SIZE(addr)    ((addr) & ~((SOC_MMU_PAGE_SIZE) - 1))

#if CONFIG_IDF_TARGET_ESP32C6
/* TEE I/DRAM */
#define SOC_S_IRAM_START      (SOC_IRAM_LOW)
#define SOC_S_IRAM_END        (SOC_S_IRAM_START + CONFIG_SECURE_TEE_IRAM_SIZE)
#define SOC_S_DRAM_START      (SOC_S_IRAM_END)
#define SOC_S_DRAM_END        (SOC_S_IRAM_END + CONFIG_SECURE_TEE_DRAM_SIZE)
#define SOC_NS_IRAM_START     (SOC_S_DRAM_END)
/* TEE I/DROM */
#define SOC_S_MMU_PAGE_NUM    (2)
#define SOC_S_IROM_LOW        (SOC_IROM_LOW)
#define SOC_S_IROM_HIGH       (SOC_IROM_LOW + SOC_S_MMU_PAGE_NUM * SOC_MMU_PAGE_SIZE)
#define SOC_S_DROM_LOW        (SOC_DROM_LOW)
#define SOC_S_DROM_HIGH       (SOC_DROM_LOW + SOC_S_MMU_PAGE_NUM * SOC_MMU_PAGE_SIZE)
/* REE I/DRAM */
#define SOC_NS_IDRAM_START    (SOC_S_DRAM_END)
#define SOC_NS_IDRAM_END      (SOC_DIRAM_DRAM_HIGH)
#elif CONFIG_IDF_TARGET_ESP32S3
/* TEE I/DRAM */
#define SOC_S_IRAM_START        (SOC_IRAM_LOW + CONFIG_ESP32S3_INSTRUCTION_CACHE_SIZE)
#define SOC_S_IRAM_END          (SOC_S_IRAM_START + CONFIG_SECURE_TEE_IRAM_SIZE)
#if defined(CONFIG_ESP32S3_DATA_CACHE_16KB) || defined(CONFIG_ESP32S3_DATA_CACHE_32KB)
#define SOC_S_DRAM_START        (SOC_DIRAM_DRAM_HIGH)
#else
#define SOC_S_DRAM_START        (0xDEADBEEF)  /* Not supported yet - TODO: IDF-7106 */
#endif
#define SOC_S_DRAM_SIZE         (CONFIG_SECURE_TEE_DRAM_SIZE - CONFIG_SECURE_TEE_STACK_SIZE - CONFIG_SECURE_TEE_INTR_STACK_SIZE)
#define SOC_S_DRAM_END          (SOC_S_DRAM_START + CONFIG_SECURE_TEE_DRAM_SIZE)
#define SOC_NS_IRAM_START       (SOC_S_IRAM_END)
/* REE I/DRAM */
#define SOC_NS_IDRAM_START    (SOC_S_IRAM_END)
#define SOC_NS_IDRAM_END      (SOC_DIRAM_IRAM_HIGH)
#define SOC_NS_DRAM_START     (SOC_DRAM_LOW)
#define SOC_NS_DRAM_END       (SOC_DIRAM_DRAM_HIGH)
#endif

#define SOC_MMU_TOTAL_SIZE                   (DRAM0_CACHE_ADDRESS_HIGH - DRAM0_CACHE_ADDRESS_LOW)
#define SOC_MMU_END_VADDR                    (SOC_DROM_LOW + SOC_MMU_TOTAL_SIZE)
#define ESP_TEE_MMU_MMAP_RESV_PAGE_NUM       (3)
#define ESP_TEE_MMU_MMAP_RESV_START_VADDR    (SOC_MMU_END_VADDR - ESP_TEE_MMU_MMAP_RESV_PAGE_NUM * SOC_MMU_PAGE_SIZE)

#ifndef __ASSEMBLER__
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include "esp_rom_sys.h"

/* Address of the _world0_entry assembler function */
extern uint32_t _world0_entry;
/* Address of the _W0_NMIExceptionVector secure interrupt handler */
extern uint32_t _W0_NMIExceptionVector;

/**
 * @brief TEE initialization function called by bootloader at boot time.
 *        Performs secure world initialization before switching to non-secure world.
 *
 * @param ns_entry_addr  entry point to the App where TEE jump after completing secure initialization
 * @param ns_drom_addr   DROM address of the selected non-secure app for determining the running non-secure app partition
 * @param tee_boot_part  partition subtype of the active TEE partition
 */
void esp_tee_init(uint32_t ns_entry_addr, uint32_t ns_drom_addr, uint8_t tee_boot_part);

/**
 * @brief Confgure World Controller to enable context switch between secure and non-secure world.
 *        Also, setup vector table for both worlds.
 *
 * @param entry_addr, in case of first boot entry point to the App where TEE jump after completing
 *                    secure initialization.
 *                    in case of return form secure service call, rturn address to the non-secure world.
 */
void esp_tee_world_ctrl_config(uint32_t entry_addr);

/**
 * @brief Initialize TEE binary addresses that the non secure
 *        app will use to interface with TEE
 */
void esp_tee_chip_app_init(void);

/**
 * @brief Chip specific TEE secure initialization except flash and cache.
 *
 * @param ns_entry_addr non-secure entry address at boot time.
 */
void esp_tee_chip_sec_init(uint32_t ns_entry_addr);

/**
 * @brief Chip specific TEE secure initialization for flash and cache.
 */
void esp_tee_chip_sec_flash_init(void);

/**
 * @brief Entry point to App after TEE initilization completes.
 *
 * @param ns_entry_addr non-secure entry address at boot time.
 */
void esp_tee_ns_app_entry(uint32_t ns_entry_addr);

/**
 * @brief Entry point to the TEE binary during secure service call.
 *        It decipher the call and dispatch it to corresponding
 *        Secure Service API in secure world.
 *
 * @param argc number of argument to the Secure Service.
 * @param ap pointer to the input argument list.
 *
 * @return return value from secure service API.
 */
int esp_tee_service_dispatcher(int argc, va_list ap);

#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
