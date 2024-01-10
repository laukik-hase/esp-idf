/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "esp_tee_test.h"

static const char *TAG = "esp_tee_app_test";

/* Sample Trusted App
 */

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_add (uint32_t a, uint32_t b)
{
    ESP_LOGD(TAG, "in %s...", __func__);
    return (a + b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_sub (uint32_t a, uint32_t b)
{
    ESP_LOGD(TAG, "in %s...", __func__);
    return (a - b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_mul (uint32_t a, uint32_t b)
{
    ESP_LOGD(TAG, "in %s...", __func__);
    return (a * b);
}

uint32_t __attribute__((__noinline__)) _ss_esp_tee_service_div (uint32_t a, uint32_t b)
{
    ESP_LOGD(TAG, "in %s...", __func__);
    return (a / b);
}
