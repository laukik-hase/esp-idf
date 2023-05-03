/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

#include <stdio.h>

/*
 * Offset for Test Secure Service APIs.
 */
typedef enum {
    TEE_TEST_SERVICE_BASE = 0x1000,
    TEE_TEST_SEC_SRV_ADD,
    TEE_TEST_SEC_SRV_SUB,
    TEE_TEST_SEC_SRV_MUL,
    TEE_TEST_SEC_SRV_DIV,
    TEE_TEST_SEC_SRV_TIMER_INIT,
    TEE_TEST_SEC_SRV_SECURE_INT,
    TEE_TEST_SEC_SRV_NON_SECURE_INT,
    TEE_TEST_SEC_INT_COUNT,
    TEE_ESP_EFUSE_REG_READ,
    TEE_TEST_SERVICE_MAX,
} tee_test_service_t;

#define TEE_TEST_INT_COUNT 2

#ifdef __cplusplus
}
#endif
