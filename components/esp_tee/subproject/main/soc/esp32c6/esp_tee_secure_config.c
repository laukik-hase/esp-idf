/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include <stdint.h>

#include "riscv/rv_utils.h"
#include "riscv/encoding.h"

#include "hal/apm_hal.h"
#include "esp_tee.h"

#include "esp_intr_alloc.h"

#define _m2u_switch(arg0, arg1)           \
  ({                                                           \
    register uintptr_t ra asm("ra") = (uintptr_t)(arg0);       \
    register uintptr_t a1 asm("a1") = (uintptr_t)(arg1);    \
    asm volatile("ecall" : :"r"(ra), "r"(a1) : );                       \
  })

#define SET_BIT(t, n)  (t |= (1UL << (n)))
#define CLR_BIT(t, n)  (t &= ~(1UL << (n)))

extern void tee_protect_isr_source(int source);

static const char *TAG = "esp_tee_secure_config";

/* NOTE: Reserved Interrupts
 * -> U-Mode
 * INTR_RESV_CLINT           BIT(0) | BIT(3) | BIT(4) | BIT(7)
 * INTR_RESV_WIFI            BIT(1)
 * INTR_RESV_BT              BIT(5) | BIT(8)
 * INTR_RESV_DISABLED        BIT(6)
 * INTR_RESV_T1_WDT          BIT(ETS_T1_WDT_INUM)
 * INTR_RESV_CACHEERR        BIT(ETS_CACHEERR_INUM)
 * INTR_RESV_MEMPROT_ERR     BIT(ETS_MEMPROT_ERR_INUM)
 * -> M-Mode - do not delegate
 * INTR_RESV_SECURE          BIT(TEE_SECURE_INUM)
 */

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
    ESP_LOGI(TAG, "Current privilege level - 0x%x", RV_READ_CSR(CSR_HPMCNTR16));

    /* NOTE: M/U-mode PLIC Special Configuration Register
     * Bit 0: Use the external PLIC registers (legacy) from the SoC (default)
     * Bit 1: Use the internal PLIC registers as per the new SoC address map
     */
    REG_SET_BIT(PLIC_MXINT_CONF_REG, BIT(0));
    REG_SET_BIT(PLIC_UXINT_CONF_REG, BIT(0));

    /* All interrupts except the TEE secure interrupt are delegated to the U-mode */
    uint32_t mideleg_val = UINT32_MAX;
    CLR_BIT(mideleg_val, TEE_SECURE_INUM);
    RV_WRITE_CSR(mideleg, mideleg_val);

    /* Enabling the TEE secure interrupt for M-mode */
    uint32_t mie_val = 0x00;
    SET_BIT(mie_val, TEE_SECURE_INUM);
    RV_WRITE_CSR(mie, mie_val);

    uint32_t uie_val = 0x00;
    RV_WRITE_CSR(uie, uie_val);

    /* Setting the M-mode vector table */
    rv_utils_set_mtvec((uint32_t)&_vector_table);

    /* TODO: IDF-8958
     * The values for the secure interrupt number and priority and
     * the interrupt priority threshold (for both M and U mode) need
     * to be investigated further
     */
#ifdef SOC_CPU_HAS_FLEXIBLE_INTC
    /* TODO: Currently, we do not allow interrupts to be set up with a priority greater than 7, see intr_alloc.c */
    esprv_intc_int_set_priority(TEE_SECURE_INUM, 7);
    esprv_intc_int_set_type(TEE_SECURE_INUM, ESP_CPU_INTR_TYPE_LEVEL);
    esprv_intc_int_set_threshold(ESP_INTR_FLAG_LEVEL1);
#endif

    RV_CLEAR_CSR(ustatus, USTATUS_UIE);
    RV_CLEAR_CSR(mstatus, MSTATUS_UIE);
    RV_CLEAR_CSR(mstatus, MSTATUS_MIE);

    ESP_LOGD(TAG, "Initial interrupt config -");
    ESP_LOGD(TAG, "mideleg: 0x%08x", RV_READ_CSR(mideleg));
    ESP_LOGD(TAG, "mie: 0x%08x", RV_READ_CSR(mie));
    ESP_LOGD(TAG, "uie: 0x%08x", RV_READ_CSR(uie));
    ESP_LOGD(TAG, "mstatus: 0x%08x", RV_READ_CSR(mstatus));
    ESP_LOGD(TAG, "ustatus: 0x%08x", RV_READ_CSR(ustatus));
    ESP_LOGD(TAG, "MX: 0x%08x | UX: 0x%08x", REG_READ(PLIC_MXINT_ENABLE_REG), REG_READ(PLIC_UXINT_ENABLE_REG));

    /* PMP, PMA and APM configuration to isolate the resources between TEE and REE. */
    esp_tee_configure_region_protection();
    esp_tee_apm_config();

    tee_protect_isr_source(ETS_LP_APM_M0_INTR_SOURCE);
    tee_protect_isr_source(ETS_LP_APM_M1_INTR_SOURCE);
    tee_protect_isr_source(ETS_HP_APM_M0_INTR_SOURCE);
    tee_protect_isr_source(ETS_HP_APM_M1_INTR_SOURCE);
    tee_protect_isr_source(ETS_HP_APM_M2_INTR_SOURCE);
    tee_protect_isr_source(ETS_HP_APM_M3_INTR_SOURCE);
    tee_protect_isr_source(ETS_LP_APM0_INTR_SOURCE);

    tee_protect_isr_source(ETS_EFUSE_INTR_SOURCE);
    tee_protect_isr_source(ETS_AES_INTR_SOURCE);
    tee_protect_isr_source(ETS_SHA_INTR_SOURCE);
}

void esp_tee_chip_sec_flash_init(void)
{
    /* TODO: To-be-implemented for C6 */
}

IRAM_ATTR inline void esp_tee_ns_app_entry(uint32_t ns_entry_addr)
{

    /* Switch HP_CPU to REE0 mode. */
    apm_tee_hal_set_master_secure_mode(HP_APM_CTRL, APM_LL_MASTER_HPCORE, APM_LL_SECURE_MODE_REE0);

    /* 2nd argument is used as magic value to detect very first M2U switch */
    /* TBD: clean this up and use proper temporary register instead of a1 */
    /* Switch to non-secure world and launch App. */
    _m2u_switch(ns_entry_addr, ESP_TEE_M2U_SWITCH_MAGIC << 12);
}
