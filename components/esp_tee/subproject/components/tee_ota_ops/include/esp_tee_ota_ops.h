/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief
 *
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_begin(void);

/**
 * @brief
 *
 * @param rel_offset
 * @param data
 * @param size
 *
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_write(uint32_t rel_offset, const void *data, size_t size);

/**
 * @brief
 *
 * @return esp_err_t
 */
esp_err_t esp_tee_ota_end(void);

#ifdef __cplusplus
}
#endif
