/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "soc/world_controller_reg.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

extern uint32_t _iram_start;

static void violation_task(void *arg)
{
    *(uint32_t *)(&_iram_start - 0x100) = 0xbadc0de;
    TEST_FAIL_MESSAGE("Permission violation interrupt should have been generated");
}

TEST_CASE("Test PMS violation on core0", "[esp_tee][panic]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 0);
}

TEST_CASE("Test PMS violation on core1", "[esp_tee][panic]")
{
    xTaskCreatePinnedToCore(violation_task, "PMS violation task", 2048, NULL, 5, NULL, 1);
}
