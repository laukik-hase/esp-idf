/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Declarations used inside TEE binary, only */

#define portNUM_PROCESSORS 2
#define TEE_SECURE_INUM    14

#ifndef __ASSEMBLER__
#include <stdbool.h>
#include <stdint.h>
#include <stdarg.h>
#include "sdkconfig.h"
#include "esp_rom_sys.h"

/* Address of the _world0_entry assembler function */
extern uint32_t _world0_entry;
/* Address of the _W0_NMIExceptionVector secure interrupt handler */
extern uint32_t _W0_NMIExceptionVector;

/**
 * @brief TEE initialization function called by bootloader at boot time.
 *        Performs secure world initialization before switching to non-secure world.
 *
 * @param w1_entry_addr entry point to the App where TEE jump after completing secure initialization.
 */
void esp_tee_init(uint32_t w1_entry_addr);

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
 * @brief Configure Permission Controller for SRAM to create the secure memory region for TEE execution.
 */
void esp_tee_pms_ram_config(void);

/**
 * @brief Configure Permission Controller for Peripheral address region to protect secure peripherals
 *        direct access from non-secure world.
 */
void esp_tee_pms_pif_config(void);

/**
 * @brief Entry point to the TEE binary during secure service call. It decipher the call and dispatch it
 *         to corresponding Secure Service API in secure world.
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

#if CONFIG_SECURE_TEE_DEBUG_MODE_ENABLE
#define tee_printf esp_rom_printf
#else
int tee_printf(const char *fmt, ...);
#endif

#ifndef __ESP_LOG_H__
#define __ESP_LOG_H__
#undef ESP_LOGI
#undef ESP_LOGE
#undef ESP_EARLY_LOGI
#undef ESP_EARLY_LOGW
#undef ESP_EARLY_LOGD
#undef ESP_EARLY_LOGE
#define ESP_LOGI( tag, format, ... )
#define ESP_LOGE( tag, format, ... )
#define ESP_EARLY_LOGI( tag, format, ... )
#define ESP_EARLY_LOGW( tag, format, ... )
#define ESP_EARLY_LOGD( tag, format, ... )
#define ESP_EARLY_LOGE( tag, format, ... )
#endif //__ESP_LOG_H__

#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
