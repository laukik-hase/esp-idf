/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>
#include "esp_tee.h"
#include "esp_tee_int.h"
#include "hal/clk_gate_ll.h"
#include "soc/timer_group_reg.h"

#define TIMER_BASE_CLK   (APB_CLK_FREQ)  /*!< Frequency of the clock on the input of the timer groups */
#define TIMER_DIVIDER         16  //  Hardware timer clock divider
#define TIMER_SCALE           (TIMER_BASE_CLK / TIMER_DIVIDER)  // convert counter value to seconds
#define TIMER_INTERVAL0_SEC   (0.8545) // sample test interval for the first timer

extern uint32_t *psecure_int_count;

static const char *TAG = "esp_tee_sec_timer";

void timer_group0_isr(void *arg)
{

    ESP_LOGI(TAG, "(%s) Timer ISR Handler from World %d!", __func__,
             esp_cpu_get_priv_mode());

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE
    /* For interrupt test. */
    *psecure_int_count = *psecure_int_count + 1;
#endif

    /* Clear interrupt */
    REG_SET_BIT(TIMG_INT_CLR_TIMERS_REG(0), TIMG_T0_INT_CLR);

    /* Re-enable the alarm. */
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);
}

/**
 * @brief Enable/Disable timer0 of Group0 for testing purpose.
 */
uint32_t tee_timer_init(uint32_t enable)
{
    uint64_t alarm_value, alarm_hi, alarm_lo;
    struct vector_desc_t timer_vd = { 0, NULL, NULL, NULL};

    // init timer_vc
    timer_vd.source = ETS_TG0_T0_LEVEL_INTR_SOURCE;
    timer_vd.isr = timer_group0_isr;

    if (!enable) {
        ESP_LOGI(TAG, "(%s) Disable!", __func__);

        esp_tee_int_unregister((void *)&timer_vd);

        /* Disable timer */
        REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_EN);
        REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);

        /* Disable and clear interrupt */
        REG_CLR_BIT(TIMG_INT_ENA_TIMERS_REG(0), TIMG_T0_INT_ENA);
        REG_SET_BIT(TIMG_INT_CLR_TIMERS_REG(0), TIMG_T0_INT_CLR);

        /* Timer Group0 peripheral module disable. */
//        DPORT_CLEAR_PERI_REG_MASK(SYSTEM_PERIP_CLK_EN0_REG, SYSTEM_TIMERGROUP_CLK_EN);
//        DPORT_SET_PERI_REG_MASK(SYSTEM_PERIP_RST_EN0_REG, SYSTEM_TIMERGROUP_RST);

        return 0;
    }

    ESP_LOGI(TAG, "(%s) Enable!", __func__);

    /* Timer Group0 peripheral module enable. */
#ifdef CONFIG_IDF_TARGET_ESP32S3
    DPORT_SET_PERI_REG_MASK(SYSTEM_PERIP_CLK_EN0_REG, SYSTEM_TIMERGROUP_CLK_EN);
    DPORT_CLEAR_PERI_REG_MASK(SYSTEM_PERIP_RST_EN0_REG, SYSTEM_TIMERGROUP_RST);
#else
    SET_PERI_REG_MASK(PCR_TIMERGROUP0_CONF_REG, PCR_TG0_CLK_EN);
    CLEAR_PERI_REG_MASK(PCR_TIMERGROUP0_CONF_REG, PCR_TG0_RST_EN);
#endif

    //timer_init()
    REG_CLR_BIT(TIMG_INT_ENA_TIMERS_REG(0), TIMG_T0_INT_ENA);
    REG_SET_BIT(TIMG_INT_CLR_TIMERS_REG(0), TIMG_T0_INT_CLR);
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_AUTORELOAD);
    REG_SET_FIELD(TIMG_T0CONFIG_REG(0), TIMG_T0_DIVIDER, TIMER_DIVIDER);
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_INCREASE);
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);
    REG_SET_BIT(TIMG_INT_ENA_TIMERS_REG(0), TIMG_T0_INT_ENA);
    REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_EN);

    //timer_set_counter_value()
    REG_SET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_HI, 0x00000000ULL);
    REG_SET_FIELD(TIMG_T0LOADLO_REG(0), TIMG_T0_LOAD_LO, 0x00000000ULL);
    REG_SET_FIELD(TIMG_T0LOAD_REG(0), TIMG_T0_LOAD, 1);

    //timer_set_alarm_value()
    alarm_value = (TIMER_INTERVAL0_SEC * TIMER_SCALE);
    alarm_hi = (uint32_t) (alarm_value >> 32);
    alarm_lo = (uint32_t)alarm_value;
    REG_SET_FIELD(TIMG_T0ALARMHI_REG(0), TIMG_T0_LOAD_HI, alarm_hi);
    REG_SET_FIELD(TIMG_T0ALARMLO_REG(0), TIMG_T0_ALARM_LO, alarm_lo);

    esp_tee_int_register((void *)&timer_vd);

    //timer_start()
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_EN);

    return 0;
}
