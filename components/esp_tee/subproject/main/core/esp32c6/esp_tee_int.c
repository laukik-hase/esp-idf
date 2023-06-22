/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "esp_tee_int.h"
#include "soc/periph_defs.h"
#include "hal/cpu_ll.h"

extern void rv_utils_mintr_enable(uint32_t intr_mask);
extern void rv_utils_mintr_disable(uint32_t intr_mask);

#define INTR_SET_SIZE      (32)
#define TG0_T0_INTR_SOURCE (51)

#define TEE_SECURE_INT_MASK_1 0x00080000 /* Timer */

/* Handler table is in xtensa_intr_asm.S */

typedef struct esprv_handler_table_entry {
    intr_handler_t handler;
    void *arg;
} esprv_handler_table_entry;

static esprv_handler_table_entry esprv_interrupt_table[TEE_MAX_INTR_SOURCE * portNUM_PROCESSORS];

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
void esprv_unhandled_interrupt(void *arg)
{
    tee_printf("Unhandled interrupt %d on cpu %d!\n", (int)arg, esp_cpu_get_core_id());
}

/**
 *  Interrupt Matrix configuration to connect hardware interrupt source to CPU pin.
 *  TODO: IDF-6905
 */
static void _intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    if (cpu_no == 0) {
        REG_WRITE((INTMTX_CORE0_WIFI_MAC_INTR_MAP_REG + (model_num << 2)), intr_num);
    } else {
#if portNUM_PROCESSORS > 1
        REG_WRITE((INTMTX_CORE0_WIFI_MAC_INTR_MAP_REG + (model_num << 2)), intr_num);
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
static void tee_set_interrupt_handler(void *arg)
{
    vector_desc_t *vd = (vector_desc_t *)arg;
    int source = vd->source;

    if ( source < 0 || source >= ETS_MAX_INTR_SOURCE ) {
        return;    /* invalid interrupt source */
    }

    /* Convert exception number to _esprv_exception_table name */
    source = source * portNUM_PROCESSORS + esp_cpu_get_core_id();

    esprv_interrupt_table[source] = (esprv_handler_table_entry) {
        .handler = vd->isr,
        .arg = arg
    };
}

int esp_tee_int_register(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    tee_set_interrupt_handler(vd);

    _intr_matrix_set(cpu, vd->source, TEE_SECURE_INUM);

    //Enable int at CPU-level;
    rv_utils_mintr_enable(1 << TEE_SECURE_INUM);

    return 0;
}

int esp_tee_int_unregister(void *arg)
{
    int cpu = esp_cpu_get_core_id();
    struct vector_desc_t *vd = (struct vector_desc_t *)arg;

    //Disable int at CPU-level;
    rv_utils_mintr_disable(1 << TEE_SECURE_INUM);

    //Setting back the default value for interrupt pin.
    _intr_matrix_set(cpu, vd->source, 16);

    return 0;
}

/* called from vectors.S */
void esp_tee_global_interrupt_handler(intptr_t sp, int mcause)
{
    uint32_t status, source = 0;

    status = REG_READ(INTMTX_CORE0_INT_STATUS_REG_1_REG);
    if (status) {
        source = TG0_T0_INTR_SOURCE;
    }

    esprv_handler_table_entry ih = esprv_interrupt_table[source];

    if (ih.handler) {
        (*ih.handler)(ih.arg);
    }
}
