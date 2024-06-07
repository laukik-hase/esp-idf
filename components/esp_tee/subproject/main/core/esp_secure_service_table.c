/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "stddef.h"
#include "secure_service_num.h"
#include "secure_service_dec.h"
#include "esp_attr.h"

typedef void (*secure_service_t)(void);

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Woverride-init"
#endif

DRAM_ATTR const secure_service_t tee_secure_service_table[] = {
    [0 ... MAX_SECURE_SERVICES - 1] = (secure_service_t)NULL,

#define __SECURE_SERVICE(nr, symbol, nargs)  [nr] = (secure_service_t)_ss_##symbol,
#include "secure_service.h"
};
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
