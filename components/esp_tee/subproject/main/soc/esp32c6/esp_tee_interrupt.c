
/*
 * SPDX-FileCopyrightText: 2020-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdint.h>
#include <assert.h>

#include "riscv/csr.h"
#include "riscv/interrupt.h"

#include "soc/interrupt_reg.h"
#include "soc/plic_reg.h"

#include "esp_tee.h"

#define SET_BIT(t, n)  (t |= (1UL << (n)))
#define CLR_BIT(t, n)  (t &= ~(1UL << (n)))

void esp_tee_intc_int_global_enable(void)
{
    /* Enabling the global M-mode and U-mode interrupts */
    RV_SET_CSR(ustatus, USTATUS_UIE);
    RV_SET_CSR(mstatus, MSTATUS_UIE);
    RV_SET_CSR(mstatus, MSTATUS_MIE);
}

void esp_tee_intc_int_enable_m(uint32_t intr_mask)
{
    // Disable all interrupts to make updating of the interrupt mask atomic.
    uint32_t old_xstatus = RV_CLEAR_CSR(mstatus, MSTATUS_MIE);
    REG_SET_BIT(PLIC_MXINT_ENABLE_REG, intr_mask);
    RV_SET_CSR(mie, intr_mask);
    RV_SET_CSR(mstatus, old_xstatus & MSTATUS_MIE);
}

void esp_tee_intc_int_disable_m(uint32_t intr_mask)
{
    // Disable all interrupts to make updating of the interrupt mask atomic.~
    uint32_t old_xstatus = RV_CLEAR_CSR(mstatus, MSTATUS_MIE);
    REG_CLR_BIT(PLIC_MXINT_ENABLE_REG, intr_mask);
    RV_CLEAR_CSR(mie, intr_mask);
    RV_SET_CSR(mstatus, old_xstatus & MSTATUS_MIE);
}

void esp_tee_intc_int_enable(uint32_t intr_mask)
{
    unsigned old_xstatus;

    // Machine mode
    // Disable all interrupts to make updating of the interrupt mask atomic.
    old_xstatus = RV_CLEAR_CSR(mstatus, MSTATUS_MIE);
    REG_SET_BIT(PLIC_MXINT_ENABLE_REG, intr_mask);
    RV_SET_CSR(mie, intr_mask);
    RV_SET_CSR(mstatus, old_xstatus & MSTATUS_MIE);

    // User mode
    // Disable all interrupts to make updating of the interrupt mask atomic.
    old_xstatus = RV_CLEAR_CSR(ustatus, USTATUS_UIE);
    REG_SET_BIT(PLIC_UXINT_ENABLE_REG, intr_mask);
    RV_SET_CSR(uie, intr_mask);
    RV_SET_CSR(ustatus, old_xstatus & USTATUS_UIE);
}

void esp_tee_intc_int_disable(uint32_t intr_mask)
{
    unsigned old_xstatus;

    // Machine mode
    // Disable all interrupts to make updating of the interrupt mask atomic.
    old_xstatus = RV_CLEAR_CSR(mstatus, MSTATUS_MIE);
    REG_CLR_BIT(PLIC_MXINT_ENABLE_REG, intr_mask);
    RV_CLEAR_CSR(mie, intr_mask);
    RV_SET_CSR(mstatus, old_xstatus & MSTATUS_MIE);

    // User mode
    // Disable all interrupts to make updating of the interrupt mask atomic.
    old_xstatus = RV_CLEAR_CSR(ustatus, USTATUS_UIE);
    REG_CLR_BIT(PLIC_UXINT_ENABLE_REG, intr_mask);
    RV_CLEAR_CSR(uie, intr_mask);
    RV_SET_CSR(ustatus, old_xstatus & USTATUS_UIE);
}

void esp_tee_intc_int_set_type(int intr_num, enum intr_type type)
{
    assert(intr_num >= 0 && intr_num < SOC_CPU_INTR_NUM);

    if (type == INTR_TYPE_LEVEL) {
        REG_CLR_BIT(PLIC_MXINT_TYPE_REG, BIT(intr_num));
        REG_CLR_BIT(PLIC_UXINT_TYPE_REG, BIT(intr_num));
    } else {
        REG_SET_BIT(PLIC_MXINT_TYPE_REG, BIT(intr_num));
        REG_SET_BIT(PLIC_UXINT_TYPE_REG, BIT(intr_num));
    }
}

void esp_tee_intc_int_set_priority(int rv_int_num, int priority)
{
    assert(rv_int_num >= 0 && rv_int_num < SOC_CPU_INTR_NUM);

    REG_WRITE(PLIC_MXINT_PRI_REG(rv_int_num), priority);
    REG_WRITE(PLIC_UXINT_PRI_REG(rv_int_num), priority);
}

void esp_tee_intc_int_set_threshold(int priority_threshold)
{
    REG_WRITE(PLIC_MXINT_THRESH_REG, priority_threshold);
    REG_WRITE(PLIC_UXINT_THRESH_REG, priority_threshold);
}

void esp_tee_intc_int_edge_ack(int intr_num)
{
    assert(intr_num >= 0 && intr_num < SOC_CPU_INTR_NUM);

    REG_SET_BIT(PLIC_MXINT_CLEAR_REG, intr_num);
    REG_SET_BIT(PLIC_UXINT_CLEAR_REG, intr_num);
}
