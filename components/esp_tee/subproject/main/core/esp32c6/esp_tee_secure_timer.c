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
#include "riscv/csr.h"
#include "soc/dport_access.h"
#include "esp_cpu.h"

#define TIMER_BASE_CLK   (APB_CLK_FREQ)  /*!< Frequency of the clock on the input of the timer groups */
#define TIMER_DIVIDER         80 //16  //  Hardware timer clock divider
#define TIMER_SCALE           (TIMER_BASE_CLK / TIMER_DIVIDER)  // convert counter value to seconds
#define TIMER_INTERVAL0_SEC   (0.8545) // sample test interval for the first timer

#define TIMER_ALARM_PERIOD_S  (1) //0.5     // Alarm period 0.5s
#define TIMER_RESOLUTION_HZ   1000000 // 1MHz resolution

extern uint32_t *psecure_int_count;

void timer_group0_isr(void *arg)
{

    tee_printf("%s %d Timer ISR Handler from World %d!!\n", __func__, __LINE__,
               RV_READ_CSR(0xc10));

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
    uint64_t alarm_value, alarm_hi, alarm_lo, reload_value;
    struct vector_desc_t timer_vd = { 0, NULL, NULL, NULL};

    // init timer_vc
    timer_vd.source = ETS_TG0_T0_LEVEL_INTR_SOURCE;
    timer_vd.isr = timer_group0_isr;

    if (!enable) {
        tee_printf("%s %d Disable!\n", __func__, __LINE__);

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

    tee_printf("%s %d Enable!\n", __func__, __LINE__);

    /* Timer Group0 peripheral module enable. */
    //periph_module_enable()
    SET_PERI_REG_MASK(PCR_TIMERGROUP0_CONF_REG, PCR_TG0_CLK_EN);
    CLEAR_PERI_REG_MASK(PCR_TIMERGROUP0_CONF_REG, PCR_TG0_RST_EN);

//timer_hal_init()
    //timer_ll_enable_clock()
    DPORT_SET_PERI_REG_MASK(PCR_TIMERGROUP0_TIMER_CLK_CONF_REG, PCR_TG0_TIMER_CLK_EN);

    //timer_ll_enable_counter()
    REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_EN);
    //timer_ll_enable_auto_reload()
    REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_AUTORELOAD);
    //timer_ll_enable_alarmd()
    REG_CLR_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);

//timer_ll_set_clock_source()
    REG_SET_FIELD(PCR_TIMERGROUP0_TIMER_CLK_CONF_REG, PCR_TG0_TIMER_CLK_SEL, 1);

//timer_ll_set_clock_prescale()
    REG_SET_FIELD(TIMG_T0CONFIG_REG(0), TIMG_T0_DIVIDER, TIMER_DIVIDER);
    //HAL_FORCE_MODIFY_U32_REG_FIELD((TIMG_T0CONFIG_REG(0), TIMG_T0_DIVIDER, TIMER_DIVIDER);
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_DIVCNT_RST);

//timer_hal_set_counter_value()
    reload_value = REG_GET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_HI);
    reload_value = reload_value << 32;
    reload_value |= REG_GET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_LO);
    REG_SET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_HI, 0x00000000ULL);
    REG_SET_FIELD(TIMG_T0LOADLO_REG(0), TIMG_T0_LOAD_LO, 0x00000000ULL);
    REG_SET_FIELD(TIMG_T0LOAD_REG(0), TIMG_T0_LOAD, 1);
    REG_SET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_HI, (reload_value >> 32));
    REG_SET_FIELD(TIMG_T0LOADLO_REG(0), TIMG_T0_LOAD_LO, (reload_value & 0xffffffff));


    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_INCREASE);

    REG_CLR_BIT(TIMG_INT_ENA_TIMERS_REG(0), TIMG_T0_INT_ENA);
    REG_SET_BIT(TIMG_INT_CLR_TIMERS_REG(0), TIMG_T0_INT_CLR);

    /**/
//    rv_utils_intr_enable(1 << TEE_SECURE_INUM);
    //esp_cpu_intr_set_priority(TEE_SECURE_INUM, 8);
    esprv_intc_int_set_priority(TEE_SECURE_INUM, 1);
//    esp_cpu_intr_set_type(TEE_SECURE_INUM, ESP_CPU_INTR_TYPE_LEVEL);
    esprv_intc_int_set_type(TEE_SECURE_INUM, ESP_CPU_INTR_TYPE_LEVEL);
    esprv_intc_int_set_threshold(1);
    /**/

    REG_SET_BIT(TIMG_INT_ENA_TIMERS_REG(0), TIMG_T0_INT_ENA);

    esp_tee_int_register((void *)&timer_vd);

    REG_SET_FIELD(TIMG_T0LOADHI_REG(0), TIMG_T0_LOAD_HI, 0x00000000ULL);
    REG_SET_FIELD(TIMG_T0LOADLO_REG(0), TIMG_T0_LOAD_LO, 0x00000000ULL);

    //timer_set_alarm_value()
    alarm_value = TIMER_RESOLUTION_HZ; //(TIMER_ALARM_PERIOD_S * TIMER_RESOLUTION_HZ);
    alarm_hi = (uint32_t) (alarm_value >> 32);
    alarm_lo = (uint32_t)alarm_value;
    REG_SET_FIELD(TIMG_T0ALARMHI_REG(0), TIMG_T0_LOAD_HI, alarm_hi);
    REG_SET_FIELD(TIMG_T0ALARMLO_REG(0), TIMG_T0_ALARM_LO, alarm_lo);
    tee_printf("ALARM LO: 0x%x\n", REG_GET_FIELD(TIMG_T0ALARMLO_REG(0), TIMG_T0_ALARM_LO));

    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_AUTORELOAD);
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);

    //timer_start()
    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_EN);
//    REG_SET_BIT(TIMG_T0CONFIG_REG(0), TIMG_T0_ALARM_EN);

#if 0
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
#endif

    return 0;
}
