/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "soc/world_controller_reg.h"
#include "soc/timer_group_reg.h"
#include "esp_tee.h"

static const char *TAG = "esp_tee_intr_test";

uint32_t *psecure_int_count = NULL;

/**
 * Secure interrupt in secure world test.
 */
int esp_tee_secure_int_test(void)
{
    volatile uint32_t secure_int_count = 0;
    tee_timer_init(1);

    psecure_int_count = (uint32_t *)&secure_int_count;

    ESP_LOGD(TAG, "WORLD register value: 0x%x",
               READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG));

    while (secure_int_count < TEE_TEST_INT_COUNT);

    tee_timer_init(0);

    ESP_LOGD(TAG, "%s Test exit from World %d!", __func__,
               READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG));

    return secure_int_count;
}


/**
 * Non-Secure interrupt in secure world test.
 */
int esp_tee_non_secure_int_test(volatile uint32_t *volatile ns_int_count)
{
    uint32_t count = 0;

    ESP_LOGD(TAG, "WORLD register value: 0x%x",
               READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG));

    count = *ns_int_count;

    while ((*ns_int_count <= TEE_TEST_INT_COUNT)) {

        if (*ns_int_count > count) {
            count = *ns_int_count;
            ESP_LOGD(TAG, "Interrupt count %d", count);
        }
    }

    ESP_LOGD(TAG, "%s Test exit from World %d!", __func__,
               READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG));

    return 0;
}

int esp_tee_test_int_count(uint32_t *secure_int_count)
{
    psecure_int_count = secure_int_count;

    return (*psecure_int_count);
}
