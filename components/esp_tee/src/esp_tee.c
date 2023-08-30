/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include <stdarg.h>
#include <sys/lock.h>
#include "secure_service_num.h"
#include "spinlock.h"
#include "esp_private/cache_utils.h"

/* XXX:
 * newlib lock relies on FreeRTOS and if the scheduler is disabled, it is a
 * no-op. Few secure services are called even before the scheduler is
 * started so there is a small window in which secure services run on both
 * cores simultaneously causing memory corruption
 */
static spinlock_t tee_entry_lock = SPINLOCK_INITIALIZER;

/**
 * TEE interface API used by untrusted side application
 * to call secure service in trusted side
 */
uint32_t esp_tee_service_call(int argc, ...)
{
    uint32_t val = 0;
    va_list ap;

    spinlock_acquire(&tee_entry_lock, SPINLOCK_WAIT_FOREVER);
    va_start(ap, argc);
#if CONFIG_IDF_TARGET_ESP32S3
    val =  _low2high_switch(argc, ap);
#elif CONFIG_IDF_TARGET_ESP32C6
    val =  _u2m_switch(argc, ap);
#endif
    va_end(ap);
    spinlock_release(&tee_entry_lock);

    return val;
}

IRAM_ATTR uint32_t esp_tee_service_call_with_noniram_intr_disabled(int argc, ...)
{
    uint32_t val = 0;
    va_list ap;

    spinlock_acquire(&tee_entry_lock, SPINLOCK_WAIT_FOREVER);
    va_start(ap, argc);

    /* NOTE: Disabling the scheduler and non-IRAM residing interrupts */
    spi_flash_op_lock();
    esp_intr_noniram_disable();

#if CONFIG_IDF_TARGET_ESP32S3
    val =  _low2high_switch(argc, ap);
#elif CONFIG_IDF_TARGET_ESP32C6
    val =  _u2m_switch(argc, ap);
#endif

    esp_intr_noniram_enable();
    spi_flash_op_unlock();

    va_end(ap);
    spinlock_release(&tee_entry_lock);

    return val;
}
