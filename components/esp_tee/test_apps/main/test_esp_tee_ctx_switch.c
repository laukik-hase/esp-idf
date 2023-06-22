/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "soc/world_controller_reg.h"
#include "secure_service_num.h"
#include "dummy_service.h"

#if __riscv
#include "riscv/csr.h"
#endif

#if CONFIG_IDF_TARGET_ESP32S3

TEST_CASE("Test single calls to sample app (basic services)", "[esp_tee]")
{
    uint32_t a, b, val, lval, world;

    a = 200; b = 100;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    printf("Sample app call for (a + b):\n");
    lval = (a + b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_ADD, a, b);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 2), "Sample app world switch failed");

    printf("Sample app call for (a - b):\n");
    lval = (a - b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_SUB, a, b);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 2), "Sample app world switch failed");

    printf("Sample app call for (a * b):\n");
    lval = (a * b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_MUL, a, b);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 2), "Sample app world switch failed");

    printf("Sample app call for (a / b):\n");
    lval = (a / b);
    val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_DIV, a, b);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 2), "Sample app world switch failed");
}

TEST_CASE("Test multiple calls to sample app (basic services)", "[esp_tee]")
{
    uint32_t val = 0, world = 0;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    for (int i = 0; i <= 1024; i++) {
        val = esp_tee_service_call(3, SS_ESP_TEE_SERVICE_ADD, i, i + 1);
        world |= READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
        TEST_ASSERT_EQUAL_UINT32((2 * i + 1), val);
        TEST_ASSERT_MESSAGE((world == 2), "Sample app world switch failed");
    }
}

#elif CONFIG_IDF_TARGET_ESP32C6

TEST_CASE("esp_tee test to call sample app", "[esp_tee]")
{
    uint32_t a, b, val, lval, world;

    a = 200; b = 100;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not NS");

    printf("Sample app call for (a + b):\n");
    lval = (a + b);
    val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_ADD, a, b);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 0), "Sample app world switch failed");

    printf("Sample app call for (a - b):\n");
    lval = (a - b);
    val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_SUB, a, b);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 0), "Sample app world switch failed");

    printf("Sample app call for (a * b):\n");
    lval = (a * b);
    val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_MUL, a, b);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 0), "Sample app world switch failed");

    printf("Sample app call for (a / b):\n");
    lval = (a / b);
    val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_DIV, a, b);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(lval, val);
    TEST_ASSERT_MESSAGE((world == 0), "Sample app world switch failed");
}

TEST_CASE("esp_tee multiple call to sample app", "[esp_tee]")
{
    uint32_t val = 0, world = 0;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not W1");

    for (int i = 0; i <= 1024; i++) {
        val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_ADD, i, i + 1);
        world |= RV_READ_CSR(0xc10);
        TEST_ASSERT_EQUAL_UINT32((2 * i + 1), val);
        TEST_ASSERT_MESSAGE((world == 0), "Sample app world switch failed");
    }
}
#endif

TEST_CASE("Custom secure service call", "[esp_tee]")
{
    dummy_secure_service();
}
