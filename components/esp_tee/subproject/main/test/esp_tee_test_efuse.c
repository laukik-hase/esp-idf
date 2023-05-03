/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee_test.h"

uint32_t tee_esp_efuse_reg_read(uint32_t reg)
{
    return (*(volatile uint32_t *)(reg));
}
