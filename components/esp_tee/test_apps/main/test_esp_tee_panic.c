/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "secure_service_num.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* ---------------------------------------------------- PMS Violation Tests ---------------------------------------------------- */

extern uint32_t _iram_start;

static void violation_task(void *arg)
{
    *(uint32_t *)(&_iram_start - 0x100) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Permission violation interrupt should have been generated");
}

TEST_CASE("Test PMS violation on core0", "[esp_tee][panic][pms_violation]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 0);
}

#if (portNUM_PROCESSORS == 2)
TEST_CASE("Test PMS violation on core1", "[esp_tee][panic][pms_violation]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 1);
}
#endif

/* ---------------------------------------------------- Basic Exceptions for TEE tests ---------------------------------------------------- */

TEST_CASE("Test StoreProhibited from TEE: Reserved memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 0);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test StoreProhibited from TEE: Text memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 1);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test StoreProhibited from TEE: Illegal memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 2);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test IllegalInstruction from TEE", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(1, SS_ESP_TEE_TEST_ILLEGAL_INSTR);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test InstrFetchProhibited from TEE: Stack memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 0);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test InstrFetchProhibited from TEE: Heap memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 1);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}

TEST_CASE("Test InstrFetchProhibited from TEE: Illegal memory", "[esp_tee][panic][exception]")
{
    uint32_t val = esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 2);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
    TEST_ASSERT_EQUAL_UINT32(0, val);
}
