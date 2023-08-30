/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Declarations used for TEE interface in the app, only.
 */

#ifndef __ASSEMBLER__
#include <stdint.h>
#include <stdarg.h>
#include "sdkconfig.h"

/**
 * @brief TEE interface API used by untrusted side application to call secure service API.
 *
 * @param argc argument count, passed to this function alog with pointer to argument list.
 *
 * @return return value from secure service API.
 */
uint32_t esp_tee_service_call(int argc, ...);

/**
 * @brief TEE interface API used by untrusted side application to call secure service API,
 *        disableds the cache and all interrupts before raising the service call.
 *
 * @param argc argument count, passed to this function alog with pointer to argument list.
 *
 * @return return value from secure service API.
 */
uint32_t esp_tee_service_call_with_noniram_intr_disabled(int argc, ...);

/**
 * @brief Low level routine to switch context form non-secur to secure world.
 *        It is called by 'esp_tee_secure_call' internally.
 *
 * @param argc argument count, passed to this function alog with pointer to argument list.
 *
 * @return return value from secure service API.
 */
#if CONFIG_IDF_TARGET_ESP32S3
uint32_t _low2high_switch(int argc, va_list ap);
#elif CONFIG_IDF_TARGET_ESP32C6
uint32_t _u2m_switch(int argc, va_list ap);
#endif

#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
