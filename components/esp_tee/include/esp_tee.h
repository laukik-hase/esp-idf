/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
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
#include "sdkconfig.h"
#include "esp_assert.h"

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
    void *world0_entry_addr;
    void *world0_secure_int;

    /* These values are addresses inside the app, used by the TEE binary to call back into
       the app at World1 privilege */
    void *world1_xt_lowint1;
    void *world1_call_start_cpu1;
    void *world1_iram_end;
} esp_tee_config_t;

extern esp_tee_config_t esp_tee_app_config;

#define ESP_TEE_CONFIG_MAGIC_WORD 0x3348AAED

#define ESP_TEE_API_MAJOR_VER 1
#define ESP_TEE_API_MINOR_VER 0

/*
 * Offset for Secure Service APIs.
 */
typedef enum {
    TEE_SECURE_SERVICE_BASE = 0x100,
    TEE_ESP_AES_GDMA_INIT,
    TEE_ESP_AES_GDMA_FREE,
    TEE_ESP_AES_CRYPT_CBC,
    TEE_ESP_AES_CRYPT_CTR,
    TEE_ESP_AES_CRYPT_CFB8,
    TEE_ESP_AES_CRYPT_CFB128,
    TEE_ESP_AES_CRYPT_OFB,
    TEE_ESP_AES_CRYPT_ECB,
    TEE_INTR_MATRIX_SET,
    TEE_TEST_AES_EXAMPLE,
    TEE_ESP_SHA1_UPDATE,
    TEE_ESP_SHA1_FINISH,
    TEE_ESP_SHA256_UPDATE,
    TEE_ESP_SHA256_FINISH,
    TEE_ESP_SHA512_UPDATE,
    TEE_ESP_SHA512_FINISH,
    TEE_ESP_SHA,
    TEE_ESP_HMAC,
    TEE_ESP_RANDOM,
    TEE_ESP_FILL_RANDOM,
    TEE_ESP_EFUSE_READ_FIELD_BLOB,
    TEE_ESP_EFUSE_CHECK_SECURE_VER,
    TEE_ESP_CHIP_REVISION,
    TEE_ESP_GET_DIS_WAFER_VER_MJR,
    ESP_TEE_GET_FLASH_GPIO_INFO,
    TEE_ESP_IS_FE_ENABLED,
    TEE_SECURE_SERVICE_MAX,
} tee_secure_service_t;

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE
#include "esp_tee_test.h"
#endif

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

#endif // ifndef __ASSEMBLER__

#if !ESP_TEE_BUILD
#include "private/esp_tee_app.h"
#else
#include "private/esp_tee_binary.h"
#endif

/* Offsets of some values in esp_tee_config_t that are used by assembly code */
#define ESP_TEE_CONFIG_OFFS_WORLD0_ENTRY_ADDR 0x0C
#define ESP_TEE_CONFIG_OFFS_WORLD0_SECURE_INT 0x10
#define ESP_TEE_CONFIG_OFFS_WORLD1_XT_LOWINT1 0x14

#ifndef __ASSEMBLER__
/* Check the offsets are correct using the C compiler */
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, world0_entry_addr) == ESP_TEE_CONFIG_OFFS_WORLD0_ENTRY_ADDR, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, world0_secure_int) == ESP_TEE_CONFIG_OFFS_WORLD0_SECURE_INT, "offset macro is wrong");
ESP_STATIC_ASSERT(offsetof(esp_tee_config_t, world1_xt_lowint1) == ESP_TEE_CONFIG_OFFS_WORLD1_XT_LOWINT1, "offset macro is wrong");
#endif // ifndef __ASSEMBLER__

#ifdef __cplusplus
}
#endif
