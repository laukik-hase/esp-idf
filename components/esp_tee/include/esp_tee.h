/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#ifndef _ESP_TEE_H
#define _ESP_TEE_H
#endif

#ifndef __ASSEMBLER__
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>
#include "soc/soc.h"
#include "sdkconfig.h"
#include "esp_attr.h"
#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/world_controller_reg.h"
#endif
#ifdef CONFIG_IDF_TARGET_ARCH_RISCV
#include "riscv/rv_utils.h"
#endif

/**
 * @brief CPU privilege mode
 */
typedef enum {
#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
    ESP_CPU_S_MODE =  1,
    ESP_CPU_NS_MODE = 2,
#else
    ESP_CPU_NS_MODE = 0,
    ESP_CPU_S_MODE =  3,
#endif
} esp_cpu_priv_mode_t;

/* Initialization: TEE configuration that defines the interface between
   the TEE and the app.

   This information is embedded in the app binary IRAM and is read and updated
   by the TEE before it loads the app, and then write-protected by the TEE.

   Note: as this structure is in IRAM, all access must be via 32-bit aligned operations.
*/
typedef struct {
    uint32_t magic_word;
    uint32_t api_major_version;
    uint32_t api_minor_version;

    /* These values are addresses inside the TEE binary, set by the TEE binary before booting the app */
    void *s_entry_addr;
    void *s_secure_int;

    /* These values are addresses inside the app, used by the TEE binary to call back into
       the app at World1 privilege */
    void *ns_int_handler;
    void *ns_call_start_cpu1;
    void *ns_iram_end;
    void *ns_entry_addr;
    void *ns_int_stack;
} esp_tee_config_t;

extern esp_tee_config_t esp_tee_app_config;

#define ESP_TEE_CONFIG_MAGIC_WORD 0x3348AAED

#define ESP_TEE_API_MAJOR_VER 1
#define ESP_TEE_API_MINOR_VER 0

/**
  * @brief  Attach an CPU interrupt to a hardware source.
  *         Since Interrupt Matrix also controls the Secure Interrupt (NMI) source configuration
  *         to CPU NMI interrupt pin, this hardware module is controlled by TEE.
  *         To enable the non-secure interrupts configuration, this API is provided as Secure Service.
  *
  * @param  int cpu_no : The CPU which the interrupt number belongs.
  *
  * @param  uint32_t model_num : The interrupt hardware source number, please see the interrupt hardware source table.
  *
  * @param  uint32_t intr_num : The interrupt number CPU, please see the interrupt cpu using table.
  *
  * @return None
  */
void tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num);

FORCE_INLINE_ATTR __attribute__((always_inline)) esp_cpu_priv_mode_t esp_cpu_get_priv_mode(void)
{
#ifdef CONFIG_IDF_TARGET_ESP32S3
    return (esp_cpu_priv_mode_t)(READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG) & \
                                 READ_PERI_REG(WCL_CORE_0_WORLD_DRAM0_PIF_REG));
#elif CONFIG_IDF_TARGET_ESP32C6
    return (esp_cpu_priv_mode_t)RV_READ_CSR(CSR_HPMCNTR16);
#endif
}

#endif // ifndef __ASSEMBLER__

#if !ESP_TEE_BUILD
#include "private/esp_tee_app.h"
#else
#include "private/esp_tee_binary.h"
#include "esp_log.h"
#endif

/* Offsets of some values in esp_tee_config_t that are used by assembly code */
#define ESP_TEE_CONFIG_OFFS_WORLD0_ENTRY_ADDR 0x0C
#define ESP_TEE_CONFIG_OFFS_WORLD0_SECURE_INT 0x10
#define ESP_TEE_CONFIG_OFFS_WORLD1_XT_LOWINT1 0x14
#define ESP_TEE_CONFIG_OFFS_NS_ENTRY_ADDR     0x20
#define ESP_TEE_CONFIG_OFFS_NS_INT_STACK      0x24

#ifndef __ASSEMBLER__
/* Check the offsets are correct using the C compiler */
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, s_entry_addr) == ESP_TEE_CONFIG_OFFS_WORLD0_ENTRY_ADDR, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, s_secure_int) == ESP_TEE_CONFIG_OFFS_WORLD0_SECURE_INT, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, ns_int_handler) == ESP_TEE_CONFIG_OFFS_WORLD1_XT_LOWINT1, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, ns_entry_addr) == ESP_TEE_CONFIG_OFFS_NS_ENTRY_ADDR, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, ns_int_stack) == ESP_TEE_CONFIG_OFFS_NS_INT_STACK, "offset macro is wrong");
#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
