/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "sdkconfig.h"
#include <sys/param.h>
#include "soc/soc_caps.h"
#include "hal/efuse_ll.h"
#include "hal/assert.h"
#include "hal/efuse_hal.h"
#include "esp_attr.h"
#ifdef CONFIG_SECURE_ENABLE_TEE
#include "esp_tee.h"
#endif


void efuse_hal_get_mac(uint8_t *mac)
{
    *((uint32_t*)&mac[0]) = efuse_ll_get_mac0();
    *((uint16_t*)&mac[4]) = (uint16_t) efuse_ll_get_mac1();
}

#if defined(CONFIG_SECURE_ENABLE_TEE) && !defined(ESP_TEE_BUILD) && !defined(BOOTLOADER_BUILD)
IRAM_ATTR uint32_t efuse_hal_chip_revision(void)
{
    return esp_tee_service_call(1, TEE_ESP_CHIP_REVISION);
}
IRAM_ATTR bool efuse_hal_get_disable_wafer_version_major(void)
{
    return esp_tee_service_call(1, TEE_ESP_GET_DIS_WAFER_VER_MJR);
}
#else
IRAM_ATTR uint32_t efuse_hal_chip_revision(void)
{
    return efuse_hal_get_major_chip_version() * 100 + efuse_hal_get_minor_chip_version();
}

IRAM_ATTR bool efuse_hal_get_disable_wafer_version_major(void)
{
    return efuse_ll_get_disable_wafer_version_major();
}
#endif

uint32_t efuse_hal_blk_version(void)
{
    return efuse_ll_get_blk_version_major() * 100 + efuse_ll_get_blk_version_minor();
}

IRAM_ATTR bool efuse_hal_flash_encryption_enabled(void)
{
    uint32_t flash_crypt_cnt = efuse_ll_get_flash_crypt_cnt();
    bool enabled = false;
    while (flash_crypt_cnt) {
        if (flash_crypt_cnt & 1) {
            enabled = !enabled;
        }
        flash_crypt_cnt >>= 1;
    }
    return enabled;
}

#if SOC_ECDSA_SUPPORTED
void efuse_hal_set_ecdsa_key(int efuse_blk)
{
    efuse_ll_set_ecdsa_key_blk(efuse_blk);

    efuse_ll_rs_bypass_update();

    efuse_hal_read();
}
#endif
