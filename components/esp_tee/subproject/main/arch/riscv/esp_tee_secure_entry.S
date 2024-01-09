/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "soc/tee_reg.h"
#include "soc/plic_reg.h"

    .global   esp_tee_service_dispatcher

    .section .data
    .align 4
    .global ns_sp
ns_sp:
    .word 0

    .align  4
    .text
    .global _sec_world_entry
    .type _sec_world_entry, @function
/* Entry point to the secure world.
 * Would be used to performed the execution environment setup for secure world.
 */
_sec_world_entry:

# Saving non-sec SP
    la t0, ns_sp
    sw sp, 0(t0)

#Switching stack to secure world
    la sp, _tee_stack # secure world stack

#Switch To TEE mode.
    li t0, TEE_M0_MODE_CTRL_REG
    li t1, 0x0 #APM_LL_SECURE_MODE_TEE
    sw t1, 0(t0)

/* Update UIE to not delegate user mode interrupt.
 * Could it be done in ecall handler?
 */
    csrwi   mideleg, 0
    csrwi   uie, 0
    csrrci  a5, mstatus, 1

    jal esp_tee_service_dispatcher

#Switch To REE0 mode.
    li t0, TEE_M0_MODE_CTRL_REG
    li t1, 0x1 #APM_LL_SECURE_MODE_REE0
    sw t1, 0(t0)

# Switching the stack back to non-secure world.
    la t0, ns_sp
    lw sp, 0(t0)
    li a1, 0x1
    fence

/* Update back UIE to delegate user mode interrupt.
 * Could it be done in ecall handler?
 */
   lui     t0, 0xffffc
   addi    t0, t0, -1
   csrw    mideleg, t0
   csrw    uie, t0
   csrrsi  t0, mstatus, 1

    ecall
    fence

    ret
