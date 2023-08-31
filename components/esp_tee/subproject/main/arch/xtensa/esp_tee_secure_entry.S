/*
 * SPDX-FileCopyrightText: 2021-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "soc/sensitive_reg.h"
#include "xtensa/corebits.h"

#define XT_STK_FRMSZ1 0x154

    .type   esp_tee_service_dispatcher, @function

    .section .w0.entry

    .global _world0_entry
    .type   _world0_entry,@function
    .align  4

_world0_entry:
    j _w0_entry
    ret

    .section .data
    .align 4
    .global w1_sp
w1_sp:
    .word 0
    .global w1_rtn
w1_rtn:
    .word 0

    .text
    .global _w0_entry
    .align  4

/* Entry point to the World0.
 * Wold be used to performed the execution environment setup for World0.
 */
_w0_entry:
    memw
    movi a12, 0x50000000
    movi a13, 0
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    addi a13, a13, 1
    s32i a13, a12, 0
    l32i a13, a12, 0
    memw

# Moving the base save area from World1 to World0 stack
    addi a14, a1, -16
    movi a12, _tee_stack # World0 stack
    addi a12, a12, -16
    l32i a13, a14, 0
    s32i a13, a12, 0
    l32i a13, a14, 4
    s32i a13, a12, 4
    l32i a13, a14, 8
    s32i a13, a12, 8
    l32i a13, a14, 12
    s32i a13, a12, 12

# Saving W1 return addr
    movi a13, w1_rtn
    s32i a0, a13, 0

# Saving W1 SP
    movi a13, w1_sp
    s32i a1, a13, 0

# Getting the stack pointer of the function which is calling this Secure Service.
    mov.n a13, a1
    addi  a13, a13, 32

    #Switching stack to World0
    addi    a1, a12, 16

# Shifting input argument according to call4 instruction
# before calling secure service entry point function in secure world
    mov.n a11, a7       # Input
    mov.n a10, a6       # arguments
    mov.n a9, a5        # to
    mov.n a8, a4        # Trusted
    mov.n a7, a3        # Services
    mov.n a6, a2        # in World0
    isync

# Moving the remaining arguments, if any, to secure stack
# copy arg above 6 from a13[32] -> a1[0]

    movi  a3, 6
    sub   a2, a2, a3
    movi  a3, 0
_loop:
    movi  a4, 4
    mull  a4, a3, a4
    add   a5, a13, a4
    l32i  a12, a5, 0
    add   a5, a1, a4
    s32i  a12, a5, 0
    addi  a3, a3, 1
    bge   a2, a3, _loop

# Re-enabling the interupt which were disabled during the W1->W0 switch.
    # Find W1 stack pointer
    movi a13, w1_sp
    l32i a13, a13, 0
    # W1 stack offset where previous world regs are stored
    addi a13, a13, -XT_STK_FRMSZ1
    # PS register offset is 80
    l32i a14, a13, 80
    # Find `INTLEVEL` (last 4 bits) from W1 PS register
    movi a13, PS_INTLEVEL_MASK
    and a12, a14, a13

    rsr  a13, PS
    movi a14, ~PS_INTLEVEL_MASK
    and  a13, a13, a14
    # Restore same `INTLEVEL` as it was before the W1->W0 switch
    or a13, a13, a12
    wsr  a13, PS
    isync

    call4 esp_tee_service_dispatcher

# Return status from TS
    mov.n a2, a6
    mov.n a3, a7
    mov.n a4, a8
    mov.n a5, a9
    mov.n a6, a10
    mov.n a7, a11

# Restore base save area.
    movi a6, w1_sp
    l32i a6, a6, 0
    addi a6, a6, -16
    addi a7, a1, -16
    l32i a8, a7, 0
    s32i a8, a6, 0
    l32i a8, a7, 4
    s32i a8, a6, 4
    l32i a8, a7, 8
    s32i a8, a6, 8
    l32i a8, a7, 12
    s32i a8, a6, 12

# Switching the stack back to W1.
    addi a1, a6, 16
    isync
    ret
