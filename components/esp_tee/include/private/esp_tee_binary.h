/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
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

/**
 * @brief Timer Group secure timer init/deinit function.
 *
 * @param enable, flag to pass init/deinit request.
 *
 * @return return value from secure service API.
 */
uint32_t tee_timer_init(uint32_t enable);

#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
