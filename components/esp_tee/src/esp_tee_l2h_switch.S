/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "xtensa/corebits.h"
#include "xtensa/xtensa_context.h"
#define XT_STK_FRMSZ1 0x154

    .data

    .align 4
    .global w1_stk_ptr
w1_stk_ptr:
    .word 0

    .text

    .global _low2high_switch
    .type   _low2high_switch,@function
    .align  4

_low2high_switch:
    entry   a1, 32
    addi a9, a1, -XT_STK_FRMSZ1
    s32i a0, a9, 0
    s32i a1, a9, 4
    s32i a2, a9, 8
    s32i a3, a9, 12
    s32i a4, a9, 16
    s32i a5, a9, 20
    s32i a6, a9, 24
    s32i a7, a9, 28
    s32i a8, a9, 32
    s32i a10, a9, 40
    s32i a11, a9, 44
    s32i a12, a9, 48
    s32i a13, a9, 52
    s32i a14, a9, 56
    s32i a15, a9, 60
    rsr a8, EXCSAVE_1
    s32i a8, a9, 36
    rsr a8, LBEG
    s32i a8, a9, 64
    rsr a8, LEND
    s32i a8, a9, 68
    rsr a8, LCOUNT
    s32i a8, a9, 72
    rsr a8, SAR
    s32i a8, a9, 76
    rsr a8, PS
    s32i a8, a9, 80
    rsr a8, EPC_1
    s32i a8, a9, 84
    movi a8, 0
    wsr a8, LCOUNT
    isync
save_stk_ptr:
    movi a8, w1_stk_ptr
    s32i a9, a8, 0

sec_entry:
    isync
    movi a9, esp_tee_app_config
    l32i a9, a9, ESP_TEE_CONFIG_OFFS_WORLD0_ENTRY_ADDR

# Keep all the interrupt silent during context switch process
    rsr  a0, PS
    movi a10, PS_INTLEVEL_MASK
    or   a0, a0, a10
    wsr  a0, PS
    isync

# Call the secure world entry point,
# which will result in World switch form W1-->W0
    callx0 a9

_w1_context_restore:
    movi a9, w1_stk_ptr
    l32i a9, a9, 0
    l32i a4, a9, 80
    movi a5, PS_INTLEVEL_MASK
    or   a4, a4, a5
    wsr a4, PS
    rsync

    l32i a0, a9, 84
    wsr a0, EPC_1
    l32i a0, a9, 76
    wsr a0, SAR
    l32i a0, a9, 64
    wsr a0, LBEG
    l32i a0, a9, 68
    wsr a0, LEND
    l32i a0, a9, 72
    wsr a0, LCOUNT
    l32i a0, a9, 36
    wsr a0, EXCSAVE_1
    isync

    l32i a0, a9, 0
    l32i a1, a9, 4
    l32i a3, a9, 12
    l32i a4, a9, 16
    l32i a5, a9, 20
    l32i a6, a9, 24
    l32i a7, a9, 28
    l32i a8, a9, 32
    l32i a10, a9, 40
    l32i a11, a9, 44
    l32i a12, a9, 48
    l32i a13, a9, 52
    l32i a14, a9, 56
    l32i a15, a9, 60
    l32i a9, a9, 36

# Re-enable the interrupt which was disabled when W0->W0 switch initiated.
    rsr  a14, PS
    movi a15, ~PS_INTLEVEL_MASK
    and  a14, a14, a15
    wsr  a14, PS
    isync

    retw
