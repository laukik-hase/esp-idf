/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_rom_efuse.h"
#include "esp_tee_efuse.h"

uint32_t esp_efuse_get_flash_gpio_info(void)
{
    return esp_rom_efuse_get_flash_gpio_info();
}
