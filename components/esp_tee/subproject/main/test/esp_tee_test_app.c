/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee_test.h"

/* Sample Trusted App
 */

uint32_t __attribute__((__noinline__)) esp_tee_service_add (uint32_t a, uint32_t b)
{
    tee_printf("%s %d\n", __func__, __LINE__);
    return (a + b);
}

uint32_t __attribute__((__noinline__)) esp_tee_service_sub (uint32_t a, uint32_t b)
{
    tee_printf("%s %d\n", __func__, __LINE__);
    return (a - b);
}

uint32_t __attribute__((__noinline__)) esp_tee_service_mul (uint32_t a, uint32_t b)
{
    tee_printf("%s %d\n", __func__, __LINE__);
    return (a * b);
}

uint32_t __attribute__((__noinline__)) esp_tee_service_div (uint32_t a, uint32_t b)
{
    tee_printf("%s %d\n", __func__, __LINE__);
    return (a / b);
}
