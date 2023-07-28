/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "secure_service_num.h"
#include "dummy_service.h"

TEST_CASE("Test single calls to sample app (basic services)", "[esp_tee][basic]")
{
    uint32_t a, b, val, lval;
    esp_cpu_priv_mode_t world;

    a = 200; b = 100;

    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Current world is not NS");

    printf("Sample app call for (a + b):\n");
    lval = (a + b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_ADD, a, b);
    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Sample app world switch failed");

    printf("Sample app call for (a - b):\n");
    lval = (a - b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_SUB, a, b);
    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Sample app world switch failed");

    printf("Sample app call for (a * b):\n");
    lval = (a * b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_MUL, a, b);
    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Sample app world switch failed");

    printf("Sample app call for (a / b):\n");
    lval = (a / b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_DIV, a, b);
    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Sample app world switch failed");
}

TEST_CASE("Test multiple calls to sample app (basic services)", "[esp_tee][basic]")
{
    uint32_t val = 0;
    esp_cpu_priv_mode_t world = 0;

    world = esp_cpu_get_priv_mode();
    TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Current world is not NS");

    for (int i = 0; i <= 1024; i++) {
        val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_ADD, i, i + 1);
        world |= esp_cpu_get_priv_mode();
        TEST_ASSERT_EQUAL_UINT32((2 * i + 1), val);

        TEST_ASSERT_MESSAGE((world == ESP_CPU_NS_MODE), "Sample app world switch failed");
    }
}

TEST_CASE("Custom secure service call", "[esp_tee][basic]")
{
    dummy_secure_service();
}
