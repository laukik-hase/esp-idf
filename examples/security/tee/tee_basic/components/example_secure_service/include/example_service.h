/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_err.h"

/**
 * @brief
 *
 * @param mode
 * @param length
 * @param iv
 * @param input
 * @param output
 *
 * @return esp_err_t
 */
esp_err_t example_sec_serv_aes_op(int mode, size_t length, unsigned char iv[16], const unsigned char *input, unsigned char *output);
