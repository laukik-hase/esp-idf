/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee.h"
#include "hal/apm_hal.h"
#include "soc/soc.h"

apm_hp_hal_region_config_data_t hp_apm_pms_data[] = {
    /* Region0: DEBUG region access. (RWX) */
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 0,
        .regn_start_addr = SOC_DEBUG_LOW,
        .regn_end_addr   = SOC_DEBUG_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Region1: I-ROM region access. (RX)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 1,
        .regn_start_addr = SOC_IROM_MASK_LOW,
        .regn_end_addr   = SOC_IROM_MASK_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region2: D-ROM region access. (R)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 2,
        .regn_start_addr = SOC_DROM_MASK_LOW,
        .regn_end_addr   = SOC_DROM_MASK_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
    /* Region3: I-Cache region access. (RX)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 3,
        .regn_start_addr = SOC_IROM_LOW,
        .regn_end_addr   = SOC_IROM_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region4: D-Cache region access. (R)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 4,
        .regn_start_addr = SOC_DROM_LOW,
        .regn_end_addr   = SOC_DROM_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
    /* Region5: LP memory region access. (RWX)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 5,
        .regn_start_addr = SOC_RTC_IRAM_LOW,
        .regn_end_addr   = SOC_RTC_IRAM_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Region6: Peripherals region access. (RW)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 6,
        .regn_start_addr = SOC_PERIPHERAL_LOW,
        .regn_end_addr   = (DR_REG_AES_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region7: Peripherals region access. (RW)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 7,
        .regn_start_addr = DR_REG_IO_MUX_BASE,
        .regn_end_addr   = (DR_REG_TEE_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region8: Peripherals region access. (RW)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 8,
        .regn_start_addr = DR_REG_MISC_BASE,
        .regn_end_addr   = (DR_REG_LP_TEE_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region9: Peripherals region access. (RW)*/
    {
        .sec_mode = APM_LL_SECURE_MODE_REE0,
        .regn_num = 9,
        .regn_start_addr = DR_REG_OPT_DEBUG_BASE,
        .regn_end_addr   = 0x600D0000, //PWDET_CONF_REG,
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
};

apm_hp_secure_mode_config_t sec_mode_data = {
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    .master_ids = 0xFFFFFFF7,
    .pms_data   = hp_apm_pms_data,
};

void esp_tee_apm_config() {
    uint32_t regn_count = sizeof(hp_apm_pms_data)/sizeof(apm_hp_hal_region_config_data_t);
    apm_hp_hal_master_sec_mode_config(&sec_mode_data, regn_count);
}
