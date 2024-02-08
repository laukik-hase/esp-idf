/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include "hal/gdma_types.h"
#include "soc/lldesc.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief
 *
 * @param input
 * @param output
 * @param periph
 */
void esp_tee_crypto_shared_gdma_start(const lldesc_t *input, const lldesc_t *output, gdma_trigger_peripheral_t periph);

/**
 * @brief
 *
 */
void esp_tee_crypto_shared_gdma_free(void);

#ifdef __cplusplus
}
#endif
