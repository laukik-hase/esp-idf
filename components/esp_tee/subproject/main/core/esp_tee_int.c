/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "esp_tee_int.h"
#include "soc/periph_defs.h"
#include "soc/interrupt_reg.h"
#include "hal/cpu_ll.h"
#include "esp_cpu.h"
#ifdef CONFIG_IDF_TARGET_ESP32S3
#include "esp32s3/rom/ets_sys.h"
#elif CONFIG_IDF_TARGET_ESP32C6
#include "esp32c6/rom/ets_sys.h"
#include "riscv/interrupt.h"
//TBD: Will be removed after MR !24515 is merged.
extern void rv_utils_mintr_enable(uint32_t intr_mask);
extern void rv_utils_mintr_disable(uint32_t intr_mask);
#endif

#define INTR_SET_SIZE      (32)

static const char *TAG = "esp_tee_intr";

typedef struct tee_handler_table_entry {
    intr_handler_t handler;
    void *arg;
} tee_handler_table_entry;

#ifdef __XTENSA__
/* Handler table is in xtensa_intr_asm.S */
extern tee_handler_table_entry _xt_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];
#define tee_interrupt_table _xt_interrupt_table
#else
static tee_handler_table_entry tee_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];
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
    if (is_source_protected(model_num)) {
        return;
    }

    if (intr_num == TEE_SECURE_INUM) {
        return;
    }

    intr_matrix_set(cpu_no, model_num, intr_num);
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

    intr_matrix_set(cpu, vd->source, TEE_SECURE_INUM);

    //Enable int at CPU-level;
#ifdef CONFIG_IDF_TARGET_ESP32S3
    esp_cpu_intr_enable(1 << TEE_SECURE_INUM);
#else //TBD: Will be removed after MR !24515 is merged.
    rv_utils_mintr_enable(1 << TEE_SECURE_INUM);
#endif

    return 0;
}

int esp_tee_int_unregister(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    //Disable int at CPU-level;
#ifdef CONFIG_IDF_TARGET_ESP32S3
    esp_cpu_intr_disable(1 << TEE_SECURE_INUM);
#else //TBD: Will be removed after MR !24515 is merged.
    rv_utils_mintr_disable(1 << TEE_SECURE_INUM);
#endif

    //Setting back the default value for interrupt pin.
    intr_matrix_set(cpu, vd->source, 16);

    return 0;
}

#ifdef CONFIG_IDF_TARGET_ESP32C6
/* called from vectors.S */
void esp_tee_global_interrupt_handler(intptr_t sp, int mcause)
{
    uint32_t status, source = 0;

    status = REG_READ(INTMTX_CORE0_INT_STATUS_REG_1_REG);
    if (status) {
        source = ETS_TG0_T0_LEVEL_INTR_SOURCE;
    }

    tee_handler_table_entry ih = tee_interrupt_table[source];

    if (ih.handler) {
        (*ih.handler)(ih.arg);
    }
}
#endif
