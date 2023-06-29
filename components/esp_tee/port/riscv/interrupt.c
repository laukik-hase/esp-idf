/*
 * SPDX-FileCopyrightText: 2020-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include "esp_attr.h"
#include "riscv/csr.h"
#include "riscv/interrupt.h"
#include "riscv/rv_utils.h"
#include "soc/interrupt_reg.h"
#include "soc/plic_reg.h"
#include "soc/soc.h"

/*************************** ESP-RV Interrupt Controller ***************************/

void esprv_intc_int_set_priority(int rv_int_num, int priority)
{
    if (rv_utils_get_curr_priv_level() == PRV_M) {
        REG_WRITE(PLIC_MXINT_PRI_REG(rv_int_num), priority);
    } else {
        REG_WRITE(PLIC_UXINT_PRI_REG(rv_int_num), priority);
    }
}

void esprv_intc_int_set_threshold(int priority_threshold)
{
    if (rv_utils_get_curr_priv_level() == PRV_M) {
        REG_WRITE(PLIC_MXINT_THRESH_REG, priority_threshold);
    } else {
        REG_WRITE(PLIC_UXINT_THRESH_REG, priority_threshold);
    }
}

void esprv_intc_int_enable(uint32_t unmask)
{
    if (rv_utils_get_curr_priv_level() == PRV_M) {
        REG_SET_BIT(PLIC_MXINT_ENABLE_REG, unmask);
        RV_SET_CSR(mie, unmask);
    } else {
        REG_SET_BIT(PLIC_UXINT_ENABLE_REG, unmask);
        RV_SET_CSR(uie, unmask);
    }
}

void esprv_intc_int_disable(uint32_t mask)
{
    if (rv_utils_get_curr_priv_level() == PRV_M) {
        REG_CLR_BIT(PLIC_MXINT_ENABLE_REG, mask);
        RV_CLEAR_CSR(mie, mask);
    } else {
        REG_CLR_BIT(PLIC_UXINT_ENABLE_REG, mask);
        RV_CLEAR_CSR(uie, mask);
    }
}

void esprv_intc_int_set_type(int intr_num, enum intr_type type)
{
    if (rv_utils_get_curr_priv_level() == PRV_M) {
        if (type == INTR_TYPE_LEVEL) {
            REG_CLR_BIT(PLIC_MXINT_TYPE_REG, (1 << intr_num));
        } else {
            REG_SET_BIT(PLIC_MXINT_TYPE_REG, (1 << intr_num));
        }
    } else {
        if (type == INTR_TYPE_LEVEL) {
            REG_CLR_BIT(PLIC_UXINT_TYPE_REG, (1 << intr_num));
        } else {
            REG_SET_BIT(PLIC_UXINT_TYPE_REG, (1 << intr_num));
        }
    }
}
