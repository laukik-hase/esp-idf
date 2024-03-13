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

/* Entry point to the secure world (i.e. M-mode) - responsible for
 * setting up the execution environment for the secure world */
    .section .text
    .align  4
    .global _sec_world_entry
    .type _sec_world_entry, @function
_sec_world_entry:
    /* Saving the U-mode (i.e. REE) stack pointer */
    la      t0, ns_sp
    sw      sp, 0(t0)

    /* Switching to the M-mode (i.e. TEE) stack */
    la      sp, _tee_stack

    /* Setup the APM for HP CPU in TEE mode */
    li      t0, TEE_M0_MODE_CTRL_REG
    mv      t1, zero                   /* APM_LL_SECURE_MODE_TEE = 0 */
    sw      t1, 0(t0)

    /* Disable the U-mode delegation of all interrupts */
    csrwi   mideleg, 0

    /* Jump to the secure service dispatcher */
    jal     esp_tee_service_dispatcher

    /* Setup the APM for HP CPU in REE mode */
    li      t0, TEE_M0_MODE_CTRL_REG
    li      t1, 0x1                      /* APM_LL_SECURE_MODE_REE = 1 */
    sw      t1, 0(t0)

    /* Switching back to the save REE stack */
    la      t0, ns_sp
    lw      sp, 0(t0)
    fence

    /* Enable the U-mode delegation of all interrupts (except the TEE secure interrupt) */
    li      t0, 0xffffbfff
    csrw    mideleg, t0

    /* Fire an M-ecall */
    mv      a1, zero
    ecall
    fence

    ret
