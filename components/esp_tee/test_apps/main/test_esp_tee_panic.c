/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "secure_service_num.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/* ---------------------------------------------------- PMS Violation Tests ---------------------------------------------------- */
#if CONFIG_IDF_TARGET_ESP32S3
extern uint32_t _iram_start;

static void violation_task(void *arg)
{
    *(uint32_t *)(&_iram_start - 0x100) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Permission violation interrupt should have been generated");
}

TEST_CASE("Test PMS violation on core0", "[pms_violation]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 0);
}

#if !CONFIG_FREERTOS_UNICORE
TEST_CASE("Test PMS violation on core1", "[pms_violation]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 1);
}
#endif
#endif

/* ---------------------------------------------------- Basic Exceptions for TEE tests ---------------------------------------------------- */

#if CONFIG_IDF_TARGET_ESP32C6
#include "soc/aes_reg.h"
#include "soc/efuse_reg.h"

TEST_CASE("Test APM violation interrupt: AES", "[pms_violation]")
{
    uint32_t val = UINT32_MAX;
    val = REG_READ(AES_DATE_REG);
    TEST_ASSERT_EQUAL(0, val);
    TEST_FAIL_MESSAGE("APM violation interrupt should have been generated");
}

TEST_CASE("Test APM violation interrupt: eFuse", "[pms_violation]")
{
    uint32_t val = UINT32_MAX;
    val = REG_READ(EFUSE_RD_SYS_PART1_DATA0_REG);
    TEST_ASSERT_EQUAL(0, val);
    TEST_FAIL_MESSAGE("APM violation interrupt should have been generated");
}

//TODO: IDF-8487: Does not work for ESP32S3
TEST_CASE("Test StoreProhibited from TEE: Reserved memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 0);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
}
#endif

TEST_CASE("Test StoreProhibited from TEE: Text memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 1);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
}

TEST_CASE("Test StoreProhibited from TEE: Illegal memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_STORE_PROHIBITED, 2);
    TEST_FAIL_MESSAGE("StoreProhibited exception should have been generated");
}

TEST_CASE("Test IllegalInstruction from TEE", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_ILLEGAL_INSTR);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
}

TEST_CASE("Test InstrFetchProhibited from TEE: Stack memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 0);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
}

TEST_CASE("Test InstrFetchProhibited from TEE: Heap memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 1);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
}

TEST_CASE("Test InstrFetchProhibited from TEE: Illegal memory", "[exception]")
{
    esp_tee_service_call(2, SS_ESP_TEE_TEST_INSTR_FETCH_PROHIBITED, 2);
    TEST_FAIL_MESSAGE("InstructionFetch exception should have been generated");
}
