/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee.h"
#include "hal/apm_hal.h"
#include "soc/soc.h"


/*----------------HP APM Configuration-----------------------*/


/* HP APM Range and Filter configuration. */
apm_ctrl_region_config_data_t hp_apm_pms_data[] = {
    /* Region0: DEBUG region access. (RWX) */
    {
        .regn_num = 0,
        .regn_start_addr = SOC_DEBUG_LOW,
        .regn_end_addr   = SOC_DEBUG_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Region1: I-ROM region access. (RX)*/
    {
        .regn_num = 1,
        .regn_start_addr = SOC_IROM_MASK_LOW,
        .regn_end_addr   = SOC_IROM_MASK_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region2: D-ROM region access. (R)*/
    {
        .regn_num = 2,
        .regn_start_addr = SOC_DROM_MASK_LOW,
        .regn_end_addr   = SOC_DROM_MASK_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
    /* Region3: I-Cache region access. (RX)*/
    {
        .regn_num = 3,
        .regn_start_addr = SOC_IROM_LOW,
        .regn_end_addr   = SOC_IROM_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region4: D-Cache region access. (R)*/
    {
        .regn_num = 4,
        .regn_start_addr = SOC_DROM_LOW,
        .regn_end_addr   = SOC_DROM_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
    /* Region5: LP memory region access. (RWX)*/
    {
        .regn_num = 5,
        .regn_start_addr = SOC_RTC_IRAM_LOW,
        .regn_end_addr   = SOC_RTC_IRAM_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Region6: Peripherals region access. (RW)*/
    {
        .regn_num = 6,
        .regn_start_addr = SOC_PERIPHERAL_LOW,
        .regn_end_addr   = (DR_REG_AES_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region7: Peripherals region access. (RW)*/
    {
        .regn_num = 7,
        .regn_start_addr = DR_REG_IO_MUX_BASE,
        .regn_end_addr   = (DR_REG_TEE_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region8: Peripherals region access. (RW)*/
    {
        .regn_num = 8,
        .regn_start_addr = DR_REG_MISC_BASE,
        .regn_end_addr   = (DR_REG_LP_TEE_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region9: Peripherals region access. (RW)*/
    {
        .regn_num = 9,
        .regn_start_addr = DR_REG_OPT_DEBUG_BASE,
        .regn_end_addr   = 0x600D0000, //PWDET_CONF_REG,
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
};

/* HP APM configuration for the Masters. */
apm_ctrl_secure_mode_config_t hp_apm_sec_mode_data = {
    .apm_ctrl   = HP_APM_CTRL,
    .apm_m_cnt  = HP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    .master_ids = 0xFFFFFFF7,
    .pms_data   = hp_apm_pms_data,
};


/*----------------LP APM0 Configuration-----------------------*/

/* LP APM0 Range and Filter configuration. */
apm_ctrl_region_config_data_t lp_apm0_pms_data[] = {
    /* Region0: LP memory. (RWX) */
    {
        .regn_num = 0,
        .regn_start_addr = SOC_RTC_IRAM_LOW,
        .regn_end_addr   = SOC_RTC_IRAM_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
};

/* LP APM0 configuration for the Masters. */
apm_ctrl_secure_mode_config_t lp_apm0_sec_mode_data = {
    .apm_ctrl   = LP_APM0_CTRL,
    .apm_m_cnt  = LP_APM0_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    .master_ids = 0x2, //Only LP_CPU here.
    .pms_data   = lp_apm0_pms_data,
};



/*----------------LP APM Configuration-----------------------*/

/* LP APM Range and Filter configuration. */
apm_ctrl_region_config_data_t lp_apm_pms_data[] = {
    /* Region0: LP memory. (RWX) */
    {
        .regn_num = 0,
        .regn_start_addr = SOC_RTC_IRAM_LOW,
        .regn_end_addr   = SOC_RTC_IRAM_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Region1: LP Peri. (RW) */
    {
        .regn_num = 1,
        .regn_start_addr = DR_REG_PMU_BASE,
        .regn_end_addr   = DR_REG_TRACE_BASE,
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
};

/* LP APM configuration for the Masters. */
apm_ctrl_secure_mode_config_t lp_apm_sec_mode_data = {
    .apm_ctrl   = LP_APM_CTRL,
    .apm_m_cnt  = LP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    .master_ids = 0x2, //Only LP_CPU here.
    .pms_data   = lp_apm_pms_data,
};


/*---------------- TEE APM API-----------------------*/

void esp_tee_apm_config() {

    /* LP APM0 configuration. */
    lp_apm0_sec_mode_data.regn_count = sizeof(lp_apm0_pms_data)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&lp_apm0_sec_mode_data);

    /* HP APM configuration. */
    hp_apm_sec_mode_data.regn_count = sizeof(hp_apm_pms_data)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&hp_apm_sec_mode_data);

    /* LP APM configuration. */
    lp_apm_sec_mode_data.regn_count = sizeof(lp_apm_pms_data)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&lp_apm_sec_mode_data);
}
