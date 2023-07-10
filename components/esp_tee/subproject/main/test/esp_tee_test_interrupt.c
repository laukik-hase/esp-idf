/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "soc/timer_group_reg.h"
#include "esp_tee.h"

#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/world_controller_reg.h"
#elif CONFIG_IDF_TARGET_ESP32C6
#include "riscv/csr.h"
#include "soc/interrupt_matrix_reg.h"
#endif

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

    ESP_LOGD(TAG, "Current WORLD is : 0x%x",
                         esp_cpu_get_priv_mode());

    while (secure_int_count < TEE_TEST_INT_COUNT);

    tee_timer_init(0);

    ESP_LOGD(TAG, "Current WORLD is : 0x%x",
                         esp_cpu_get_priv_mode());

    return secure_int_count;
}


/**
 * Non-Secure interrupt in secure world test.
 */
int esp_tee_non_secure_int_test(volatile uint32_t *volatile ns_int_count)
{
    uint32_t count = 0;

    ESP_LOGD(TAG, "Current WORLD is : 0x%x",
                         esp_cpu_get_priv_mode());

    count = *ns_int_count;

    while ((*ns_int_count <= TEE_TEST_INT_COUNT)) {

        if (*ns_int_count > count) {
            count = *ns_int_count;
            ESP_LOGD(TAG, "Interrupt count %d", count);
        }
    }

    ESP_LOGD(TAG, "Current WORLD is : 0x%x",
                         esp_cpu_get_priv_mode());

    return 0;
}

int esp_tee_test_int_count(uint32_t *secure_int_count)
{
    psecure_int_count = secure_int_count;

    return (*psecure_int_count);
}
