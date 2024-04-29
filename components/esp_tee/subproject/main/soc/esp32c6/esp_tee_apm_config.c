/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee.h"
#include "esp_tee_int.h"
#include "hal/apm_hal.h"
#include "soc/spi_mem_reg.h"
#include "soc/soc.h"
#include "soc/efuse_reg.h"

#define SRAM_IRAM_ORIG (SOC_IRAM_LOW + CONFIG_SECURE_TEE_IRAM_SIZE + CONFIG_SECURE_TEE_DRAM_SIZE)

extern void tee_apm_violation_isr(void *arg);

static const char *TAG = "esp_tee_apm";

/*----------------HP APM Configuration-----------------------*/


/* HP APM Range and Filter configuration. */
apm_ctrl_region_config_data_t hp_apm_pms_data[] = {
#if 0
    /* Region0: I-ROM region access. (RX)*/
    {
        .regn_num = 0,
        .regn_start_addr = SOC_IROM_MASK_LOW,
        .regn_end_addr   = SOC_IROM_MASK_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region1: D-ROM region access. (R)*/
    {
        .regn_num = 1,
        .regn_start_addr = SOC_DROM_MASK_LOW,
        .regn_end_addr   = SOC_DROM_MASK_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
    /* Region2: I-Cache region access. (RX)*/
    {
        .regn_num = 2,
        .regn_start_addr = SOC_IROM_LOW,
        .regn_end_addr   = SOC_IROM_HIGH,
        .regn_pms        = 0x5,
        .filter_enable   = 1,
    },
    /* Region3: D-Cache region access. (R)*/
    {
        .regn_num = 3,
        .regn_start_addr = SOC_DROM_LOW,
        .regn_end_addr   = SOC_DROM_HIGH,
        .regn_pms        = 0x4,
        .filter_enable   = 1,
    },
#endif
    /* Region4: LP memory region access. (RWX)*/
    {
        .regn_num = 3,
        .regn_start_addr = SOC_RTC_IRAM_LOW,
        .regn_end_addr   = SOC_RTC_IRAM_HIGH,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
    /* Next entry for MMU peripheral protection. */
    {
        .regn_num = 4,
        .regn_start_addr = SOC_PERIPHERAL_LOW,
        .regn_end_addr   = (SPI_MEM_MMU_ITEM_CONTENT_REG(0) - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region5: Peripherals region access. (RW)*/
    /* TODO: Only the AES and SHA peripherals are protected
     * RSA, ECC, DS and HMAC are open to the REE side
     */
    {
        .regn_num = 5,
        .regn_start_addr = SPI_MEM_MMU_POWER_CTRL_REG(0),
        .regn_end_addr   = (DR_REG_AES_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region6: Peripherals region access. (RW)*/
    {
        .regn_num = 6,
        .regn_start_addr = DR_REG_RSA_BASE,
        .regn_end_addr   = (DR_REG_TEE_BASE - 0x4),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region7: Peripherals region access. (RW)*/
    {
        .regn_num = 7,
        .regn_start_addr = DR_REG_MISC_BASE,
        .regn_end_addr   = (DR_REG_PMU_BASE - 0x04),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region8: Peripherals region access. (RW)*/
    {
        .regn_num = 8,
        .regn_start_addr = DR_REG_TRACE_BASE,
        .regn_end_addr   = 0x600D0000,
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region9: IRAM region access. (RW)*/
    {
        .regn_num = 9,
        .regn_start_addr = SRAM_IRAM_ORIG,
        .regn_end_addr   = SOC_IRAM_HIGH,
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
};

/* NOTE: Following are the master IDs for setting the security mode and access through APM:
 * +---------+-------------+
 * |   Bit   |   Source    |
 * +---------+-------------+
 * | 0       | HP CPU      |
 * | 1       | LP CPU      |
 * | 2       | reserved    |
 * | 3       | SDIO_SLV    |
 * | 4       | reserved    |
 * | 5       | MEM_MONITOR |
 * | 6       | TRACE       |
 * | 7~15    | reserved    |
 * | 16      | SPI2        |
 * | 17      | Dummy-1     |
 * | 18      | UHCI        |
 * | 19      | I2S         |
 * | 20      | Dummy-4     |
 * | 21      | Dummy-5     |
 * | 22      | AES         |
 * | 23      | SHA         |
 * | 24      | ADC         |
 * | 25      | PARLIO      |
 * | 26~31   | Dummy-10~15 |
 * +---------+-------------+
 */

/* HP APM configuration for the Masters. */
apm_ctrl_secure_mode_config_t hp_apm_sec_mode_data = {
    .apm_ctrl   = HP_APM_CTRL,
    .apm_m_cnt  = HP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    /* Except crypto DMA (AES and SHA) and HP CPU, all other masters will be switch to REE0 mode - refer above note */
    .master_ids = 0xFF3FFFFE,
    .pms_data   = hp_apm_pms_data,
};

/*----------------HP APM TEE Configuration-----------------------*/

/* HP APM Range and Filter configuration. */
apm_ctrl_region_config_data_t hp_apm_pms_data_tee[] = {
    /* Region10: TEE All access enable. (RW)*/
    {
        .regn_num = 10,
        .regn_start_addr = 0x0,
        .regn_end_addr   = ~0x0,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
};

apm_ctrl_secure_mode_config_t hp_apm_sec_mode_data_tee = {
    .apm_ctrl   = HP_APM_CTRL,
    .apm_m_cnt  = HP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_TEE,
    /* Crypto DMA will be switch to TEE mode - refer above note*/
    .master_ids = 0xC00001,
    .pms_data   = hp_apm_pms_data_tee,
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
    /* Region1: LP Peri 1. (RW) */
    /* NOTE: eFuse BLK2 has been protected here */
    {
        .regn_num = 1,
        .regn_start_addr = DR_REG_PMU_BASE,
        .regn_end_addr   = (EFUSE_RD_SYS_PART1_DATA0_REG - 0x04),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
    /* Region2: LP Peri 2. (RW) */
    {
        .regn_num = 2,
        .regn_start_addr = EFUSE_RD_USR_DATA0_REG,
        .regn_end_addr   = (DR_REG_TRACE_BASE - 0x04),
        .regn_pms        = 0x6,
        .filter_enable   = 1,
    },
};

/* LP APM configuration for the Masters. */
apm_ctrl_secure_mode_config_t lp_apm_sec_mode_data = {
    .apm_ctrl   = LP_APM_CTRL,
    .apm_m_cnt  = LP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_REE0,
    .master_ids = 0x3, //Only HP_CPU & LP_CPU here.
    .pms_data   = lp_apm_pms_data,
};


/* LP APM Range and Filter configuration. */
apm_ctrl_region_config_data_t lp_apm_pms_data_tee[] = {
    /* Region3: TEE All access enable. (RW)*/
    {
        .regn_num = 3,
        .regn_start_addr = 0x0,
        .regn_end_addr   = ~0x0,
        .regn_pms        = 0x7,
        .filter_enable   = 1,
    },
};

apm_ctrl_secure_mode_config_t lp_apm_sec_mode_data_tee = {
    .apm_ctrl   = LP_APM_CTRL,
    .apm_m_cnt  = LP_APM_MAX_ACCESS_PATH,
    .sec_mode   = APM_LL_SECURE_MODE_TEE,
    /* HP CPU and LP CPU will be switch to TEE mode */
    .master_ids = 0x00003,
    .pms_data   = lp_apm_pms_data_tee,
};

/*---------------- TEE APM API-----------------------*/

void esp_tee_apm_int_enable(apm_ctrl_secure_mode_config_t *sec_mode_data)
{

    for (int i = 0; i < sec_mode_data->apm_m_cnt; i++)
    {
        apm_ctrl_path_t *apm_excp_data = calloc(1, sizeof(apm_ctrl_path_t));
        assert(apm_excp_data != NULL);

        apm_excp_data->apm_ctrl = sec_mode_data->apm_ctrl;
        apm_excp_data->apm_m_path = i;

        uint32_t intr_src_num = UINT32_MAX;
        esp_err_t err = apm_hal_apm_ctrl_get_int_src_num(apm_excp_data, &intr_src_num);
        assert(err == ESP_OK);

        struct vector_desc_t apm_vd = {0};
        apm_vd.source = (int)intr_src_num;
        apm_vd.isr = tee_apm_violation_isr;
        apm_vd.arg = (void *)apm_excp_data;

        /* Register interrupt handler with TEE. */
        esp_tee_int_register((void *)&apm_vd);

        /* Enable APM Ctrl intewrrupt for access path(M[0:n]) */
        apm_hal_apm_ctrl_exception_clear(apm_excp_data);
        apm_hal_apm_ctrl_interrupt_enable(apm_excp_data, true);
    }

}

void esp_tee_apm_config(void)
{

    /* Disable all control filter first to have full access of address rage. */
    apm_hal_apm_ctrl_filter_enable_all(false);

    /* LP APM0 configuration. */
    lp_apm0_sec_mode_data.regn_count = sizeof(lp_apm0_pms_data) / sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&lp_apm0_sec_mode_data);

    /* LP APM0 interrupt configuration. */
    esp_tee_apm_int_enable(&lp_apm0_sec_mode_data);
    ESP_LOGD(TAG, "[REE0] LP_APM0 configured");

    /* LP APM TEE configuration. */
    lp_apm_sec_mode_data_tee.regn_count = sizeof(lp_apm_pms_data_tee)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&lp_apm_sec_mode_data_tee);
    ESP_LOGD(TAG, "[TEE] LP_APM configured");

    /* LP APM configuration. */
    lp_apm_sec_mode_data.regn_count = sizeof(lp_apm_pms_data) / sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&lp_apm_sec_mode_data);
    /* LP APM interrupt configuration. */
    esp_tee_apm_int_enable(&lp_apm_sec_mode_data);
    ESP_LOGD(TAG, "[REE0] LP_APM configured");

    /* HP APM TEE configuration. */
    hp_apm_sec_mode_data_tee.regn_count = sizeof(hp_apm_pms_data_tee)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&hp_apm_sec_mode_data_tee);
    ESP_LOGD(TAG, "[TEE] HP_APM configured");

    /* HP APM configuration. */
    hp_apm_sec_mode_data.regn_count = sizeof(hp_apm_pms_data)/sizeof(apm_ctrl_region_config_data_t);
    apm_hal_apm_ctrl_master_sec_mode_config(&hp_apm_sec_mode_data);
    /* HP APM interrupt configuration. */
    esp_tee_apm_int_enable(&hp_apm_sec_mode_data);
    ESP_LOGD(TAG, "[REE0] HP_APM configured");
}
