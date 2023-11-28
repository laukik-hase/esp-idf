/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#ifdef CONFIG_IDF_TARGET_ESP32S3
#define TEE_MAX_INTR_SOURCE 95
#elif CONFIG_IDF_TARGET_ESP32C6
#define TEE_MAX_INTR_SOURCE 77
#endif

#ifndef __ASSEMBLER__

#include <stdlib.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Function prototype for interrupt handler function */
typedef void (*intr_handler_t)(void *arg);

typedef struct vector_desc_t vector_desc_t;

struct vector_desc_t {
    int source: 8;
    intr_handler_t isr;
    void *arg;
    vector_desc_t *next;
};

int esp_tee_int_register(void *arg);

int esp_tee_int_unregister(void *arg);

#ifdef __cplusplus
}
#endif

#endif //__ASSEMBLER__
