/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "esp_flash_partitions.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief
 *
 * @param tee_ota_info
 * @return uint8_t
 */
uint8_t bootloader_utility_tee_get_boot_partition(const esp_partition_pos_t *tee_ota_info);

/**
 * @brief
 *
 * @param tee_ota_info
 * @param partition
 * @return esp_err_t
 */
esp_err_t bootloader_utility_tee_set_boot_partition(const esp_partition_pos_t *tee_ota_info, const esp_partition_info_t *tee_try_part);

/**
 * @brief
 *
 * @param tee_ota_info
 * @return uint8_t
 */
uint8_t bootloader_utility_tee_get_next_update_partition(const esp_partition_pos_t *tee_ota_info);

/**
 * @brief
 *
 * @param tee_ota_info
 * @return esp_err_t
 */
esp_err_t bootloader_utility_tee_mark_app_valid_and_cancel_rollback(const esp_partition_pos_t *tee_ota_info);

#ifdef CONFIG_IDF_TARGET_ESP32C6
/**
 * @brief
 *
 * @param
 * @return uint32_t
 */
uint32_t bootloader_flash_execute_command_common(
     uint8_t command,
     uint32_t addr_len, uint32_t address,
     uint8_t dummy_len,
     uint8_t mosi_len, uint32_t mosi_data,
     uint8_t miso_len);
#endif

#ifdef __cplusplus
}
#endif
