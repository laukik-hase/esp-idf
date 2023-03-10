/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "freertos/xtensa_rtos.h"

/* NMI handler that runs in the app (non-secure world) but
   calls into the TEE binary

   Override the default _xt_nmi with a version that loads
   esp_tee_world0_secure_int and then calls into the TEE binary at
   this address.

   This has to be in a separate function because NMIExceptionVector doesn't have
   space for a literal pool.
*/
    .global    _xt_nmi
    .global     xt_nmi
    .set        xt_nmi, _xt_nmi
    .section    .esp_tee_xt_nmi.text,"ax"
    .type       _xt_nmi,@function
    .align      4
    .literal_position
_xt_nmi:
    /* call0 esp_tee_app_config.world0_secure_int */
    movi a0, esp_tee_app_config
    l32i a0, a0, ESP_TEE_CONFIG_OFFS_WORLD0_SECURE_INT
    beqz a0, .L_xt_nmi_exit /* if not initialized yet, don't load it! */
    callx0 a0
    /* doesn't return, callx0 used as jump here */
.L_xt_nmi_exit:
    rsr     a0, EXCSAVE + XCHAL_NMILEVEL    /* restore a0 */
    rfi     XCHAL_NMILEVEL

// hook exists to ensure this version of the function is linked
    .global nmi_app_handler_impl
nmi_app_handler_impl:
