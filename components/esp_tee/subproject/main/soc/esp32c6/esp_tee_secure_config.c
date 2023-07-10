/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include <stdint.h>
#include "riscv/rv_utils.h"
#include "esp_tee.h"

extern uint32_t _vector_table;
extern int esp_tee_service_dispatcher(int argc, va_list ap);

void esp_tee_chip_app_init()
{
    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.s_entry_addr = &esp_tee_service_dispatcher;

    return;
}

void esp_tee_chip_sec_init(uint32_t ns_entry_addr)
{
    typedef void (*entry_t)(void) __attribute__((noreturn));
    entry_t entry = ((entry_t) ns_entry_addr);

    rv_utils_set_mtvec((uint32_t)&_vector_table);
    tee_printf("TEE starts...\n");
    tee_printf("Privilege level...0x%x\n", RV_READ_CSR(CSR_HPMCNTR16));

    REG_SET_BIT(PLIC_UXINT_CONF_REG, BIT(0));
    RV_WRITE_CSR(mideleg, 0x1C11);
    RV_WRITE_CSR(mie, 0xffffff21);
    RV_WRITE_CSR(uie, 0xffffbfff);
    RV_SET_CSR(mstatus, MSTATUS_UIE);

    uint32_t mstat = RV_READ_CSR(mstatus);
    mstat |= MSTATUS_UIE;
    RV_WRITE_CSR(mstatus, mstat);

    tee_printf("TEE Init done!\n");
    tee_printf("Launching App...\n");
    asm volatile("ecall\n");
    asm volatile("fence\n");
    /* Switch to non-secure world and launch App. */
    (*entry)();

    return;
}
