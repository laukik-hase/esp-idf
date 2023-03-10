/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include <stdarg.h>
#include <sys/lock.h>

static _lock_t tee_entry_lock;

/**
 * TEE interface API used by untrusted side application
 * to call secure service in trusted side
 */
uint32_t esp_tee_service_call(int argc, ...)
{
    uint32_t val = 0;
    va_list ap;

    _lock_acquire(&tee_entry_lock);
    va_start(ap, argc);
    val =  _low2high_switch(argc, ap);
    va_end(ap);
    _lock_release(&tee_entry_lock);

    return val;
}

/**
 * Secure Service call to attach an CPU interrupt to a hardware source.
 */
void tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    esp_tee_service_call(4, TEE_INTR_MATRIX_SET, cpu_no, model_num, intr_num);
}
