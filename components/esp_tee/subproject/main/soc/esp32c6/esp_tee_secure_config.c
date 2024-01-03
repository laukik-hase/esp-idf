/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include <stdint.h>
#include "riscv/rv_utils.h"
#include "hal/apm_hal.h"
#include "esp_tee.h"

#define _m2u_switch(arg0, arg1)           \
  ({                                                           \
    register uintptr_t ra asm("ra") = (uintptr_t)(arg0);       \
    register uintptr_t a1 asm("a1") = (uintptr_t)(arg1);    \
    asm volatile("ecall" : :"r"(ra), "r"(a1) : );                       \
  })

static const char *TAG = "esp_tee_secure_config";

extern uint32_t _vector_table;
extern uint32_t _sec_world_entry;
extern void esp_tee_configure_region_protection(void);
extern void esp_tee_apm_config(void);

void esp_tee_chip_app_init()
{
    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.s_entry_addr = &_sec_world_entry;

    return;
}

void esp_tee_chip_sec_init(uint32_t ns_entry_addr)
{

    rv_utils_set_mtvec((uint32_t)&_vector_table);

    ESP_LOGD(TAG, "Privilege level...0x%x\n", RV_READ_CSR(CSR_HPMCNTR16));

    REG_SET_BIT(PLIC_UXINT_CONF_REG, BIT(0));
    RV_WRITE_CSR(mideleg, 0x1C11);
    RV_WRITE_CSR(mie, 0xffffff21);
    RV_WRITE_CSR(uie, 0xffffbfff);
    RV_SET_CSR(mstatus, MSTATUS_UIE);

    uint32_t mstat = RV_READ_CSR(mstatus);
    mstat |= MSTATUS_UIE;
    RV_WRITE_CSR(mstatus, mstat);

    /* TODO: IDF-8958
     * The values for the secure interrupt number and priority and
     * the interrupt priority threshold (for both M and U mode) need
     * to be investigated further
     */
#ifdef SOC_CPU_HAS_FLEXIBLE_INTC
    esprv_intc_int_set_priority(TEE_SECURE_INUM, 1);
    esprv_intc_int_set_type(TEE_SECURE_INUM, ESP_CPU_INTR_TYPE_LEVEL);
    esprv_intc_int_set_threshold(1);
#endif

    /* PMP, PMA and APM configuration to isolate the resources between TEE and REE. */
    esp_tee_configure_region_protection();
    esp_tee_apm_config();

    return;
}

void esp_tee_chip_sec_flash_init(void)
{
    /* TODO: To-be-implemented for C6 */
}

IRAM_ATTR inline void esp_tee_ns_app_entry(uint32_t ns_entry_addr)
{

    /* Switch HP_CPU to REE0 mode. */
    apm_tee_hal_set_master_secure_mode(HP_APM_CTRL, APM_LL_MASTER_HPCORE, APM_LL_SECURE_MODE_REE0);

    /* Switch to non-secure world and launch App. */
    _m2u_switch(ns_entry_addr, 0);
}
