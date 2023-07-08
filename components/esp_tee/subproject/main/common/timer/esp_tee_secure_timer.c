/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stddef.h>
#include "esp_tee.h"
#include "esp_tee_int.h"
#include "hal/timer_ll.h"
#include "hal/clk_gate_ll.h"
#include "soc/timer_group_reg.h"

#ifdef CONFIG_IDF_TARGET_ESP32S3
#define TIMER_DIVIDER         16  //  Hardware timer clock divider
#else
#define TIMER_DIVIDER         80  //  Hardware timer clock divider
#endif

#define TIMER_RESOLUTION_HZ   1000000 // 1MHz resolution
#define TIMER_ALARM_PERIOD_S  (0.3)   // sample test interval for the first timer

extern uint32_t *psecure_int_count;

static const char *TAG = "esp_tee_sec_timer";

/* TEE uses Group0 Timer0 */
timg_dev_t *thw = (&TIMERG0);
#define TEE_SECURE_TIMER 0

void timer_group0_isr(void *arg)
{

    ESP_LOGI(TAG, "(%s) Timer ISR Handler from World %d!", __func__,
             esp_cpu_get_priv_mode());

#if CONFIG_SECURE_TEE_TEST_MODE_ENABLE
    /* For interrupt test. */
    *psecure_int_count = *psecure_int_count + 1;
#endif

    /* Clear interrupt */
    timer_ll_clear_intr_status(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER));

    /* Re-enable the alarm. */
    timer_ll_enable_alarm(thw, TEE_SECURE_TIMER, true);
}

/**
 * @brief Enable/Disable timer0 of Group0 for testing purpose.
 */
uint32_t tee_timer_init(uint32_t enable)
{
    uint64_t alarm_value;
    struct vector_desc_t timer_vd = { 0, NULL, NULL, NULL};

    // init timer_vc
    timer_vd.source = ETS_TG0_T0_LEVEL_INTR_SOURCE;
    timer_vd.isr = timer_group0_isr;

    if (!enable) {
        ESP_LOGI(TAG, "(%s) Disable!", __func__);

        esp_tee_int_unregister((void *)&timer_vd);

        /* Disable timer */
        timer_ll_enable_counter(thw, TEE_SECURE_TIMER, false);
        timer_ll_enable_auto_reload(thw, TEE_SECURE_TIMER, false);
        timer_ll_enable_alarm(thw, TEE_SECURE_TIMER, false);

        /* Disable and clear interrupt */
        timer_ll_enable_intr(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER), false);
        timer_ll_clear_intr_status(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER));

        /* Timer Group0 peripheral module disable. */
        //periph_ll_disable_clk_set_rst(PERIPH_TIMG0_MODULE);

        return 0;
    }

    ESP_LOGI(TAG, "(%s) Enable!", __func__);

    /* Timer Group0 peripheral module enable. */
    periph_ll_enable_clk_clear_rst(PERIPH_TIMG0_MODULE);

    // stop counter, alarm, auto-reload at first place
    timer_ll_enable_clock(thw, TEE_SECURE_TIMER, true);
    timer_ll_enable_counter(thw, TEE_SECURE_TIMER, false);
    timer_ll_enable_auto_reload(thw, TEE_SECURE_TIMER, false);
    timer_ll_enable_alarm(thw, TEE_SECURE_TIMER, false);

    // set clock source
    timer_ll_set_clock_source(thw, TEE_SECURE_TIMER, GPTIMER_CLK_SRC_DEFAULT);
    timer_ll_set_clock_prescale(thw, TEE_SECURE_TIMER, TIMER_DIVIDER);

    // initialize counter value to zero
    timer_ll_set_reload_value(thw, TEE_SECURE_TIMER, 0);
    timer_ll_trigger_soft_reload(thw, TEE_SECURE_TIMER);

    // set counting direction
    timer_ll_set_count_direction(thw, TEE_SECURE_TIMER, GPTIMER_COUNT_UP);

    // disable interrupt
    timer_ll_enable_intr(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER), false);
    // clear pending interrupt event
    timer_ll_clear_intr_status(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER));

#ifdef SOC_CPU_HAS_FLEXIBLE_INTC
    esprv_intc_int_set_priority(TEE_SECURE_INUM, 1);
    esprv_intc_int_set_type(TEE_SECURE_INUM, ESP_CPU_INTR_TYPE_LEVEL);
    esprv_intc_int_set_threshold(1);
#endif

    esp_tee_int_register((void *)&timer_vd);

    // enable timer interrupt
    timer_ll_enable_intr(thw, TIMER_LL_EVENT_ALARM(TEE_SECURE_TIMER), true);

    // set timer alarm
    timer_ll_set_reload_value(thw, TEE_SECURE_TIMER, 0);
    alarm_value = (TIMER_ALARM_PERIOD_S * TIMER_RESOLUTION_HZ);
    timer_ll_set_alarm_value(thw, TEE_SECURE_TIMER, alarm_value);

    timer_ll_enable_auto_reload(thw, TEE_SECURE_TIMER, true);
    timer_ll_enable_alarm(thw, TEE_SECURE_TIMER, true);

    timer_ll_enable_counter(thw, TEE_SECURE_TIMER, true);

    return 0;
}
