/*
 * SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"

#ifdef __cplusplus
extern "C" {
#endif

// TEE otadata magic is derived from sha256 of "tee_ota" string
#define TEE_OTADATA_MAGIC 0x4337e1e1

/* TEE OTA selection structure (two copies in the TEE OTA data partition) */
typedef struct {
    uint32_t magic;          // A magic byte for otadata structure
    uint8_t version;         // OTA image version
    uint8_t boot_partition;  // This is the default boot partition if try_partition is –1
    uint8_t ota_state;       // OTA_DATA states for checking operability of the app
    uint8_t reserved_1;      // Reserved field 1
    uint32_t reserved_2;     // Reserved field 2
    uint32_t crc;            // CRC32 of all fields in the structure
} esp_tee_ota_select_entry_t;

// OTA_DATA states for checking operability of the app.
typedef enum {
    ESP_TEE_OTA_IMG_NEW             = 0x00U,  /*!< Monitor the first boot - the bootloader changes the state to PENDING_VERIFY. */
    ESP_TEE_OTA_IMG_PENDING_VERIFY  = 0x01U,  /*!< If encountered during the second boot, the bootloader changes the state to INVALID. */
    ESP_TEE_OTA_IMG_INVALID         = 0x02U,  /*!< App was confirmed as workable - can boot and work without limits. */
    ESP_TEE_OTA_IMG_VALID           = 0x03U,  /*!< App was confirmed as non-workable - will not selected to boot at all. */
    ESP_TEE_OTA_IMG_UNDEFINED       = 0xFFU,  /*!< Undefined. App can boot and work without limits. */
} esp_tee_ota_img_states_t;

/**
 * @brief
 *
 * @param tee_otadata
 * @param offset
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_utils_write_tee_otadata_sector(esp_tee_ota_select_entry_t *tee_otadata, uint32_t offset) __attribute__((weak));

/**
 * @brief
 *
 * @param tee_ota_info
 * @param two_otadata
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_utils_read_tee_otadata(const esp_partition_pos_t *tee_ota_info, esp_tee_ota_select_entry_t *two_otadata) __attribute__((weak));

/**
 * @brief
 *
 * @param mode
 * @param part
 * @param data
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_utils_verify_image(esp_image_load_mode_t mode, const esp_partition_pos_t *part, esp_image_metadata_t *data) __attribute__((weak));

#ifdef __cplusplus
}
#endif
