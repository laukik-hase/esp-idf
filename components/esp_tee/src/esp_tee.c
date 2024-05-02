/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdarg.h>

#include "esp_tee.h"
#include "esp_private/cache_utils.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "secure_service_num.h"

static SemaphoreHandle_t s_tee_mutex = NULL;
static StaticSemaphore_t s_tee_mutex_buf;

IRAM_ATTR static void init_mutex(void)
{
    static bool is_first_call = true;
    if (is_first_call) {
        s_tee_mutex = xSemaphoreCreateMutexStatic(&s_tee_mutex_buf);
        is_first_call = false;
    }
}

IRAM_ATTR static uint32_t ree_to_tee_switch(int argc, va_list ap)
{
    uint32_t val = UINT32_MAX;
#if CONFIG_IDF_TARGET_ESP32S3
        val =  _low2high_switch(argc, ap);
#elif CONFIG_IDF_TARGET_ESP32C6
        val =  _u2m_switch(argc, ap);
#endif
    return val;
}

/**
 * TEE interface API used by untrusted side application
 * to call secure service in trusted side
 */
IRAM_ATTR uint32_t esp_tee_service_call(int argc, ...)
{
    init_mutex();

    uint32_t val = UINT32_MAX;
    va_list ap;
    va_start(ap, argc);

    if (xTaskGetSchedulerState() == taskSCHEDULER_RUNNING) {
        if (xSemaphoreTake(s_tee_mutex, portMAX_DELAY) == pdTRUE) {
            val = ree_to_tee_switch(argc, ap);
            xSemaphoreGive(s_tee_mutex);
        }
    } else {
        val = ree_to_tee_switch(argc, ap);
    }

    va_end(ap);
    return val;
}

IRAM_ATTR uint32_t esp_tee_service_call_with_noniram_intr_disabled(int argc, ...)
{
    uint32_t val = UINT32_MAX;
    va_list ap;
    va_start(ap, argc);

    /* NOTE: Disabling the scheduler and non-IRAM residing interrupts */
    spi_flash_op_lock();
    esp_intr_noniram_disable();

    val = ree_to_tee_switch(argc, ap);

    esp_intr_noniram_enable();
    spi_flash_op_unlock();

    va_end(ap);
    return val;
}
