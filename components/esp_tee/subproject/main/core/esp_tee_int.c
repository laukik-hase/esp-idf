/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "esp_tee_int.h"
#include "soc/periph_defs.h"
#include "soc/interrupt_reg.h"
#include "hal/cpu_ll.h"
#include "esp_cpu.h"

#define INTR_SET_SIZE            (32)

#define INTR_DISABLED_INUM       (6)
#define INTR_SYSTIMER_TICK_INUM  (11)  /* TODO: Only for testing purposes */

static const char *TAG = "esp_tee_intr";

typedef struct tee_handler_table_entry {
    intr_handler_t handler;
    void *arg;
} tee_handler_table_entry;

#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
/* Handler table is in xtensa_intr_asm.S */
extern tee_handler_table_entry _xt_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];
#define tee_interrupt_table _xt_interrupt_table
#else
static tee_handler_table_entry tee_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];
#endif

#ifdef CONFIG_IDF_TARGET_ESP32C6
/* TODO: Move to a dedicated header */
extern void esp_tee_intc_int_enable(uint32_t intr_mask);
extern void esp_tee_intc_int_disable(uint32_t intr_mask);
extern void esp_tee_intc_int_enable_m(uint32_t intr_mask);
extern void esp_tee_intc_int_disable_m(uint32_t intr_mask);
#endif

static uint32_t protected_sources[4];

static bool is_source_protected(int source)
{
    uint32_t base = source / INTR_SET_SIZE;
    uint32_t offset = source % INTR_SET_SIZE;

    return (protected_sources[base] & (1 << offset));
}

void tee_protect_isr_source(int source)
{
    uint32_t base = source / INTR_SET_SIZE;
    uint32_t offset = source % INTR_SET_SIZE;

    protected_sources[base] |= (1 << offset);
}

/**
 * Default handler for unhandled interrupts.
 */
void tee_unhandled_interrupt(void *arg)
{
    ESP_LOGE(TAG, "Unhandled interrupt %d on cpu %d!", (int)arg, esp_cpu_get_core_id());
}

/**
 * Interrupt Matrix configuration API to call from non-secure world.
 */
void tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    if (is_source_protected(model_num) || intr_num == TEE_SECURE_INUM) {
        return;
    }

#if CONFIG_IDF_TARGET_ESP32C6
    /* TODO: Handling of U-mode interrupts in M-mode is still pending
     *
     * 1. Switch to U-mode: Enable delegation of all interrupts to U-mode
     *    (except the TEE secure interrupt)
     * 2. Switch to M-mode: Revoke delegation of all interrupts to U-mode
     * 3. [WIP] If an user interrupt occurs in M-mode, find the source and
     *    switch to U-mode for servicing it. Do so while not manipulating
     *    the U-mode configuration (registers, stack, etc.)
     */
    if (intr_num != ETS_INVALID_INUM) {
        if (intr_num == INTR_DISABLED_INUM) {
            esp_tee_intc_int_disable(BIT(intr_num));
        } else {
            esp_tee_intc_int_enable(BIT(intr_num));
        }
    }
#endif

    esp_rom_route_intr_matrix(cpu_no, model_num, intr_num);
}

/**
 * This function registers a handler for the specified interrupt. The "arg"
 * parameter specifies the argument to be passed to the handler when it is
 * invoked. The function returns the address of the previous handler.
 * On error, it returns 0.
 */
static intr_handler_t tee_set_interrupt_handler(void *arg)
{
    tee_handler_table_entry *entry;
    intr_handler_t           old;
    vector_desc_t *vd = (vector_desc_t *)arg;
    int source = vd->source;

    if ( source < 0 || source >= ETS_MAX_INTR_SOURCE ) {
        return 0;    /* invalid interrupt source */
    }

    /* Convert exception number to _xt_exception_table name */
    source = source * portNUM_PROCESSORS + esp_cpu_get_core_id();

    entry = tee_interrupt_table + source;
    old   = entry->handler;

    if (vd->isr) {
        entry->handler = vd->isr;
        entry->arg     = vd->arg;
    } else {
        entry->handler = &tee_unhandled_interrupt;
        entry->arg     = (void *)source;
    }

    return ((old == &tee_unhandled_interrupt) ? 0 : old);
}

int esp_tee_int_register(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    tee_set_interrupt_handler(vd);

#if CONFIG_IDF_TARGET_ESP32C6
    esp_tee_intc_int_enable_m(BIT(TEE_SECURE_INUM));
#endif

    esp_rom_route_intr_matrix(cpu, vd->source, TEE_SECURE_INUM);

    return 0;
}

int esp_tee_int_unregister(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

#if CONFIG_IDF_TARGET_ESP32C6
    esp_tee_intc_int_disable_m(BIT(TEE_SECURE_INUM));
#endif

    //Setting back the default value for interrupt pin.
    esp_rom_route_intr_matrix(cpu, vd->source, 16);

    return 0;
}

#ifdef CONFIG_IDF_TARGET_ESP32C6
// EFUSE_INTR, LP_APM_M0_INTR, LP_APM_M1_INTR
#define TEE_SECURE_INT_MASK_0  (0x00304000)
// HP_APM_M0_INTR, HP_APM_M1_INTR, HP_APM_M2_INTR, HP_APM_M3_INTR, LP_APM0_INTR, TG0_T0_INTR
#define TEE_SECURE_INT_MASK_1  (0x000800F8)
// AES_INTR, SHA_INTR, RSA_INTR, ECC_INTR
#define TEE_SECURE_INT_MASK_2  (0x00001E00)
#define FIND_MSB_SET(n) (31 - __builtin_clz(n))

/* called from vectors.S */
void esp_tee_global_interrupt_handler(intptr_t sp, int mcause)
{
    uint32_t status = 0, source = 0;

    while(1) {
        if ((status = TEE_SECURE_INT_MASK_0 &
                      REG_READ(INTMTX_CORE0_INT_STATUS_REG_0_REG))) {
            source = FIND_MSB_SET(status);
        } else if ((status = TEE_SECURE_INT_MASK_1 &
                             REG_READ(INTMTX_CORE0_INT_STATUS_REG_1_REG))) {
            source = FIND_MSB_SET(status) + 32;
        } else if ((status = TEE_SECURE_INT_MASK_2 &
                         REG_READ(INTMTX_CORE0_INT_STATUS_REG_2_REG))) {
            source = FIND_MSB_SET(status) + 64;
        }

        if (!status) {
            break;
        }

        ESP_LOGW(TAG, "Found intr src: %d", source);

        tee_handler_table_entry ih = tee_interrupt_table[source];

        if (ih.handler) {
            (*ih.handler)(ih.arg);
        }

        status = 0; source = 0;
    }
}
#endif
