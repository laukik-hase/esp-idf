/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "esp_tee_int.h"
#include "soc/periph_defs.h"
#include "esp32s3/rom/ets_sys.h"
#include "soc/interrupt_reg.h"
#include "hal/cpu_ll.h"
#include "esp_cpu.h"

static const char *TAG = "esp_tee_intr";

/* Typedef for C-callable interrupt handler function */
typedef void (*xt_handler)(void *);

/* Handler table is in xtensa_intr_asm.S */

typedef struct xt_handler_table_entry {
    void *handler;
    void *arg;
} xt_handler_table_entry;

extern xt_handler_table_entry _xt_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];

static uint32_t protected_sources[4];

static bool is_source_protected(int source)
{
    uint32_t base = source / 32;
    uint32_t offset = source % 32;

    return (protected_sources[base] & (1 << offset));
}

void tee_protect_isr_source(int source)
{
    uint32_t base = source / 32;
    uint32_t offset = source % 32;

    protected_sources[base] |= (1 << offset);
}

/**
 * Default handler for unhandled interrupts.
 */
void xt_unhandled_interrupt(void *arg)
{
    ESP_LOGE(TAG, "Unhandled interrupt %d on cpu %d!", (int)arg, esp_cpu_get_core_id());
}

/**
 *  Interrupt Matrix configuration to connect hardware interrupt source to CPU pin.
 *  TODO: IDF-6905
 */
static void _intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    if (cpu_no == 0) {
        REG_WRITE((INTERRUPT_CORE0_MAC_INTR_MAP_REG + (model_num << 2)), intr_num);
    } else {
#if portNUM_PROCESSORS > 1
        REG_WRITE((INTERRUPT_CORE1_MAC_INTR_MAP_REG + (model_num << 2)), intr_num);
#endif
    }
}

/**
 * Interrupt Matrix configuration API to call from non-secure world.
 */
void tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    if (is_source_protected(model_num)) {
        return;
    }

    if (intr_num == TEE_SECURE_INUM) {
        return;
    }

    _intr_matrix_set(cpu_no, model_num, intr_num);
}

/**
 * This function registers a handler for the specified interrupt. The "arg"
 * parameter specifies the argument to be passed to the handler when it is
 * invoked. The function returns the address of the previous handler.
 * On error, it returns 0.
 */
static xt_handler tee_set_interrupt_handler(void *arg)
{
    xt_handler_table_entry *entry;
    xt_handler               old;
    vector_desc_t *vd = (vector_desc_t *)arg;
    int source = vd->source;

    if ( source < 0 || source >= ETS_MAX_INTR_SOURCE ) {
        return 0;    /* invalid interrupt source */
    }

    /* Convert exception number to _xt_exception_table name */
    source = source * portNUM_PROCESSORS + esp_cpu_get_core_id();

    entry = _xt_interrupt_table + source;
    old   = entry->handler;

    if (vd->isr) {
        entry->handler = vd->isr;
        entry->arg     = vd->arg;
    } else {
        entry->handler = &xt_unhandled_interrupt;
        entry->arg     = (void *)source;
    }

    return ((old == &xt_unhandled_interrupt) ? 0 : old);
}

int esp_tee_int_register(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    tee_set_interrupt_handler(vd);

    _intr_matrix_set(cpu, vd->source, TEE_SECURE_INUM);

    //Enable int at CPU-level;
    esp_cpu_intr_enable(1 << TEE_SECURE_INUM);

    return 0;
}

int esp_tee_int_unregister(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    //Disable int at CPU-level;
    esp_cpu_intr_disable(1 << TEE_SECURE_INUM);

    //Setting back the default value for interrupt pin.
    _intr_matrix_set(cpu, vd->source, 16);

    return 0;
}
