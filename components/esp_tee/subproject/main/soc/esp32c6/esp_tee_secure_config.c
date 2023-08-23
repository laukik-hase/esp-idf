/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include <stdint.h>
#include "riscv/rv_utils.h"
#include "esp_tee.h"

#define _m2u_switch(arg0, arg1)           \
  ({                                                           \
    register uintptr_t ra asm("ra") = (uintptr_t)(arg0);       \
    register uintptr_t a1 asm("a1") = (uintptr_t)(arg1);    \
    asm volatile("ecall" : :"r"(ra), "r"(a1) : );                       \
  })

extern uint32_t _vector_table;
extern uint32_t _sec_world_entry;
extern void esp_tee_configure_region_protection(void);

void esp_tee_chip_app_init()
{
    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.s_entry_addr = &_sec_world_entry;

    return;
}

void esp_tee_chip_sec_init(uint32_t ns_entry_addr)
{

    rv_utils_set_mtvec((uint32_t)&_vector_table);

    REG_SET_BIT(PLIC_UXINT_CONF_REG, BIT(0));
    RV_WRITE_CSR(mideleg, 0x1C11);
    RV_WRITE_CSR(mie, 0xffffff21);
    RV_WRITE_CSR(uie, 0xffffbfff);
    RV_SET_CSR(mstatus, MSTATUS_UIE);

    uint32_t mstat = RV_READ_CSR(mstatus);
    mstat |= MSTATUS_UIE;
    RV_WRITE_CSR(mstatus, mstat);

    esp_tee_configure_region_protection();

    return;
}

void esp_tee_chip_sec_flash_init(void)
{
  /* TODO: To-be-implemented for C6 */
}

IRAM_ATTR inline void esp_tee_ns_app_entry(uint32_t ns_entry_addr)
{

    /* Switch to non-secure world and launch App. */
    _m2u_switch(ns_entry_addr, 0);
}
