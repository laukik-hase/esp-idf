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

#define ALIGN_DOWN_TO_MMU_PAGE_SIZE(addr)  ((addr) & ~((SOC_MMU_PAGE_SIZE) - 1))

extern uint32_t _iram_start;
extern uint32_t _instruction_reserved_start;

/* ---------------------------------------------------- PMS Violation Tests ---------------------------------------------------- */
#if CONFIG_IDF_TARGET_ESP32S3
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

/* TODO: [IDF-8487] Does not work for ESP32S3 */
/* TEE IRAM: Reserved/Vector-table boundary */
TEST_CASE("Test TEE-TEE violation: IRAM (W1)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_IRAM_REG1_WRITE_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}
#endif

/* Illegal memory space: Write */
TEST_CASE("Test TEE-TEE violation: Reserved (W1)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_RESV_REG1_WRITE_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* Illegal memory space: Execution */
TEST_CASE("Test TEE-TEE violation: Reserved (X1)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_RESV_REG1_EXEC_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IRAM: Reserved/Vector-table boundary */
TEST_CASE("Test TEE-TEE violation: IRAM (W1)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_IRAM_REG1_WRITE_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IRAM: Vector table region */
TEST_CASE("Test TEE-TEE violation: IRAM (W2)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_IRAM_REG2_WRITE_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DRAM: Stack region */
TEST_CASE("Test TEE-TEE violation: DRAM (X1)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_DRAM_REG1_EXEC_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DRAM: Heap region */
TEST_CASE("Test TEE-TEE violation: DRAM (X2)", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_DRAM_REG2_EXEC_VIOLATION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* Illegal Instruction */
TEST_CASE("Test TEE-TEE violation: Illegal Instruction", "[exception]")
{
    esp_tee_service_call(1, SS_ESP_TEE_TEST_ILLEGAL_INSTRUCTION);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TODO: For ESP32-S3, as the memory layout is different, we would need to change the addresses used here */
#if CONFIG_IDF_TARGET_ESP32C6
/* TEE DRAM -REE IRAM Boundary */
TEST_CASE("Test REE-TEE isolation: DRAM (R1)", "[exception]")
{
    uint32_t* val = (uint32_t *)(&_iram_start - 0x04);
    TEST_ASSERT_EQUAL(0, *val);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DRAM -REE IRAM Boundary */
TEST_CASE("Test REE-TEE isolation: DRAM (W1)", "[exception]")
{
    *(uint32_t *)(&_iram_start - 0x04) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IRAM region */
TEST_CASE("Test REE-TEE isolation: IRAM (R1)", "[exception]")
{
    uint32_t *val = (uint32_t *)(&_iram_start - (CONFIG_SECURE_TEE_IRAM_SIZE + CONFIG_SECURE_TEE_DRAM_SIZE) + 0x04);
    TEST_ASSERT_EQUAL(0, *val);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IRAM region */
TEST_CASE("Test REE-TEE isolation: IRAM (W1)", "[exception]")
{
    *(uint32_t *)(&_iram_start - (CONFIG_SECURE_TEE_IRAM_SIZE + CONFIG_SECURE_TEE_DRAM_SIZE) + 0x04) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IROM region */
TEST_CASE("Test REE-TEE isolation: IROM (R1)", "[exception]")
{
    uint32_t *val = (uint32_t *)(SOC_IROM_LOW + 0x04);
    TEST_ASSERT_EQUAL(0, *val);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE IROM region */
TEST_CASE("Test REE-TEE isolation: IROM (W1)", "[exception]")
{
    *(uint32_t *)(SOC_IROM_LOW + 0x04) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DROM - REE IROM boundary */
TEST_CASE("Test REE-TEE isolation: DROM (R1)", "[exception]")
{
    const uint32_t test_addr = ALIGN_DOWN_TO_MMU_PAGE_SIZE((uint32_t)&_instruction_reserved_start);
    uint32_t *val = (uint32_t *)(test_addr - 0x04);
    TEST_ASSERT_EQUAL(0, *val);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DROM - REE IROM boundary */
TEST_CASE("Test REE-TEE isolation: DROM (W1)", "[exception]")
{
    const uint32_t test_addr = ALIGN_DOWN_TO_MMU_PAGE_SIZE((uint32_t)&_instruction_reserved_start);
    *(uint32_t *)(test_addr - 0x04) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Exception should have been generated");
}
/* TEE DROM - Reserved pages */
TEST_CASE("Test REE-TEE isolation: DROM (R2)", "[exception]")
{
    const uint32_t test_addr = SOC_DROM_HIGH - SOC_MMU_PAGE_SIZE;
    volatile uint32_t *val = (uint32_t *)(test_addr - 0x04);
    TEST_ASSERT_EQUAL(0, *val);
    TEST_FAIL_MESSAGE("Exception should have been generated");
}

/* TEE DROM - Reserved pages */
TEST_CASE("Test REE-TEE isolation: DROM (W2)", "[exception]")
{
    const uint32_t test_addr = SOC_DROM_HIGH - 3 * SOC_MMU_PAGE_SIZE;
    *(uint32_t *)(test_addr + 0x04) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Exception should have been generated");
}
#endif
