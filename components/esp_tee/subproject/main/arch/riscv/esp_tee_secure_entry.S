/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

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

    jal esp_tee_service_dispatcher

# Switching the stack back to non-secure world.
    la t0, ns_sp
    lw sp, 0(t0)
    li a1, 0x1
    fence

    ecall
    fence

    ret
