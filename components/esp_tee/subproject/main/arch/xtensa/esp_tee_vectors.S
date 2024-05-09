/*
 * SPDX-FileCopyrightText: 2021-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_private/panic_reason.h"
#include "sdkconfig.h"
#include "soc/soc.h"

#include "soc/world_controller_reg.h"
#include "soc/interrupt_reg.h"
#include "xtensa/xtensa_context.h"
#include "esp_tee.h"

#ifndef CONFIG_SECURE_TEE_TEST_MODE
// EFUSE_INT, SPI_MEM_REJECT_INTR
#define TEE_SECURE_INT_MASK_1  (0x10000010)
#else
// TG0_T1_INTR
#define TEE_SECURE_INT_MASK_1  (0x10040010)
#endif
// RSA_INTR, AES_INTR, SHA_INTR, DMA_APB_PMS_MONITOR_VIOLATE_INTR
// CORE_x_IRAM0_PMS_MONITOR_VIOLATE_INTR, CORE_x_DRAM0_PMS_MONITOR_VIOLATE_INTR
// CORE_x_PIF_PMS_MONITOR_VIOLATE_INTR, CORE_x_PIF_PMS_MONITOR_VIOLATE_SIZE_INTR
// BACKUP_PMS_VIOLATE_INT, CACHE_COREx_ACS_INT, CACHE_COREx_ACS_INT
#define TEE_SECURE_INT_MASK_2  (0xFFF07000)

/*
--------------------------------------------------------------------------------
  Defines used to access _xtos_interrupt_table.
--------------------------------------------------------------------------------
*/
#define XIE_HANDLER     0
#define XIE_ARG         4
#define XIE_SIZE        8

/*
  Macro get_percpu_entry_for - convert a per-core ID into a multicore entry.
  Basically does reg=reg*portNUM_PROCESSORS+current_core_id
  Multiple versions here to optimize for specific portNUM_PROCESSORS values.
*/
    .macro get_percpu_entry_for reg scratch
#if (portNUM_PROCESSORS == 1)
    /* No need to do anything */
#elif  (portNUM_PROCESSORS == 2)
    /* Optimized 2-core code. */
    getcoreid \scratch
    addx2 \reg,\reg,\scratch
#else
    /* Generalized n-core code. Untested! */
    movi \scratch,portNUM_PROCESSORS
    mull \scratch,\reg,\scratch
    getcoreid \reg
    add \reg,\scratch,\reg
#endif
   .endm

/*
 * SPILL_ALL_WINDOWS
 *
 * Spills all windowed registers (i.e. registers not visible as
 * A0-A15) to their ABI-defined spill regions on the stack.
 *
 * Unlike the Xtensa HAL implementation, this code requires that the
 * EXCM and WOE bit be enabled in PS, and relies on repeated hardware
 * exception handling to do the register spills.  The trick is to do a
 * noop write to the high registers, which the hardware will trap
 * (into an overflow exception) in the case where those registers are
 * already used by an existing call frame.  Then it rotates the window
 * and repeats until all but the A0-A3 registers of the original frame
 * are guaranteed to be spilled, eventually rotating back around into
 * the original frame.  Advantages:
 *
 * - Vastly smaller code size
 *
 * - More easily maintained if changes are needed to window over/underflow
 *   exception handling.
 *
 * - Requires no scratch registers to do its work, so can be used safely in any
 *   context.
 *
 * - If the WOE bit is not enabled (for example, in code written for
 *   the CALL0 ABI), this becomes a silent noop and operates compatbily.
 *
 * - Hilariously it's ACTUALLY FASTER than the HAL routine.  And not
 *   just a little bit, it's MUCH faster.  With a mostly full register
 *   file on an LX6 core (ESP-32) I'm measuring 145 cycles to spill
 *   registers with this vs. 279 (!) to do it with
 *   xthal_spill_windows().
 */

.macro SPILL_ALL_WINDOWS
#if XCHAL_NUM_AREGS == 64
        and a12, a12, a12
        rotw 3
        and a12, a12, a12
        rotw 3
        and a12, a12, a12
        rotw 3
        and a12, a12, a12
        rotw 3
        and a12, a12, a12
        rotw 4
#elif XCHAL_NUM_AREGS == 32
        and a12, a12, a12
        rotw 3
        and a12, a12, a12
        rotw 3
        and a4, a4, a4
        rotw 2
#else
#error Unrecognized XCHAL_NUM_AREGS
#endif
.endm

/*
--------------------------------------------------------------------------------
  Macro extract_msb - return the input with only the highest bit set.

  Input  : "ain"  - Input value, clobbered.
  Output : "aout" - Output value, has only one bit set, MSB of "ain".
  The two arguments must be different AR registers.
--------------------------------------------------------------------------------
*/
    .macro  extract_msb     aout ain
1:
    addi    \aout, \ain, -1         /* aout = ain - 1        */
    and     \ain, \ain, \aout       /* ain  = ain & aout     */
    bnez    \ain, 1b                /* repeat until ain == 0 */
    addi    \aout, \aout, 1         /* return aout + 1       */
    .endm

/*
--------------------------------------------------------------------------------
Context save routine.
--------------------------------------------------------------------------------
*/
    .section .data
    .align      4
_sp_save_area:
    .word 0

    .section .text,"ax"
    .type       _tee_context_save,@function
    .align      4

_tee_context_save:
    s32i    a2,  sp, XT_STK_A2
    s32i    a3,  sp, XT_STK_A3
    s32i    a4,  sp, XT_STK_A4
    s32i    a5,  sp, XT_STK_A5
    s32i    a6,  sp, XT_STK_A6
    s32i    a7,  sp, XT_STK_A7
    s32i    a8,  sp, XT_STK_A8
    s32i    a9,  sp, XT_STK_A9
    s32i    a10, sp, XT_STK_A10
    s32i    a11, sp, XT_STK_A11

    s32i    a14, sp, XT_STK_A14
    s32i    a15, sp, XT_STK_A15

    rsr     a3,  SAR
    s32i    a3,  sp, XT_STK_SAR
    rsr     a3,  LBEG
    s32i    a3,  sp, XT_STK_LBEG
    rsr     a3,  LEND
    s32i    a3,  sp, XT_STK_LEND
    rsr     a3,  LCOUNT
    s32i    a3,  sp, XT_STK_LCOUNT

     mov     a9,  a0                     /* preserve ret addr */

    /* Spill live window frames by calling SPILL_ALL_WINDOWS here */
    s32i    a12, sp, XT_STK_TMP0        /* temp. save stuff in stack frame */
    s32i    a13, sp, XT_STK_TMP1
    s32i    a9,  sp, XT_STK_TMP2

    l32i    a12, sp, XT_STK_A12         /* recover original a9,12,13 */
    l32i    a13, sp, XT_STK_A13
    l32i    a9,  sp, XT_STK_A9

    rsr     a2, PS                     /* to be restored after SPILL_ALL_WINDOWS */
    movi    a0, PS_INTLEVEL_MASK
    and     a3, a2, a0                 /* get the current INTLEVEL */
    bgeui   a3, XCHAL_EXCM_LEVEL, 2f   /* calculate max(INTLEVEL, XCHAL_EXCM_LEVEL) */
    movi    a3, XCHAL_EXCM_LEVEL
2:
    movi    a0, PS_UM | PS_WOE         /* clear EXCM, enable window overflow, set new INTLEVEL */
    or      a3, a3, a0
    wsr     a3, ps
    rsr     a0, EPC1                   /* to be restored after SPILL_ALL_WINDOWS */

    addi    sp,  sp, XT_STK_FRMSZ      /* go back to spill register region */
    SPILL_ALL_WINDOWS                  /* place the live register windows there */
    addi    sp,  sp, -XT_STK_FRMSZ     /* return the current stack pointer and proceed with context     save*/

    wsr     a2, PS                     /* restore to the value at entry */
    rsync
    wsr     a0, EPC1                   /* likewise */

    l32i    a12, sp, XT_STK_TMP0       /* restore the temp saved registers */
    l32i    a13, sp, XT_STK_TMP1       /* our return address is there */
    l32i    a9,  sp, XT_STK_TMP2

    mov     a0, a9                      /* retrieve ret addr */
    ret

/*
--------------------------------------------------------------------------------
Context restore routine.
--------------------------------------------------------------------------------
*/
    .section .text,"ax"
    .type       _tee_context_restore,@function
    .align      4

_tee_context_restore:

    l32i    a2,  sp, XT_STK_LBEG
    l32i    a3,  sp, XT_STK_LEND
    wsr     a2,  LBEG
    l32i    a2,  sp, XT_STK_LCOUNT
    wsr     a3,  LEND
    wsr     a2,  LCOUNT

    l32i    a3,  sp, XT_STK_SAR
    l32i    a2,  sp, XT_STK_A2
    wsr     a3,  SAR
    l32i    a3,  sp, XT_STK_A3
    l32i    a4,  sp, XT_STK_A4
    l32i    a5,  sp, XT_STK_A5
    l32i    a6,  sp, XT_STK_A6
    l32i    a7,  sp, XT_STK_A7
    l32i    a8,  sp, XT_STK_A8
    l32i    a9,  sp, XT_STK_A9
    l32i    a10, sp, XT_STK_A10
    l32i    a11, sp, XT_STK_A11

    l32i    a12, sp, XT_STK_A12
    l32i    a13, sp, XT_STK_A13
    l32i    a14, sp, XT_STK_A14
    l32i    a15, sp, XT_STK_A15

    ret

/*
--------------------------------------------------------------------------------
NMI Exception.
NMI Exceptions are used as secure interrupt and handle in secure world(W0).
--------------------------------------------------------------------------------
*/
    .section .data
    .align      4
statustable_reg:
    .word WCL_CORE_0_STATUSTABLE12_REG
    .word WCL_CORE_1_STATUSTABLE12_REG

    .begin      literal_prefix .NMIExceptionVector.text
    .section    .NMIExceptionVector.text, "ax"
    .global     _W0_NMIExceptionVector
    .type       _W0_NMIExceptionVector,@function
    .align      4
_W0_NMIExceptionVector:
    j  _w0_xt_nmi
    .end        literal_prefix


    .section .text,"ax"
    .type       _w0_xt_nmi,@function
    .align      4
_w0_xt_nmi:
    /* Switch DBUS World Controller to W0*/
    movi a14, 0x50000000
    movi a15, 0
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    l32i a15, a14, 0
    memw

#TBD:: a13, a14, a15 destroyed here during WC configuration
    getcoreid a13
    movi    a14, statustable_reg
    addx4   a14, a13, a14
    l32i    a15, a14, 0
    l32i    a15, a15, 0
    movi    a14, 0x1
    and     a15, a15, a14
    mov     a13, a0  /* preserve a0, in case of coming from W0 */
    beqz    a15, 1f  /* if not coming from W1, skip WC configuration. */

    getcoreid  a13
    beqz    a13, _core_0_config
    /* Need to configure World Controller for return to W1 */
    movi    a0,  WCL_CORE_1_WORLD_PREPARE_REG
    movi    a15, 0x2
    s32i    a15, a0, 0
    movi    a0,  WCL_CORE_1_WORLD_TRIGGER_ADDR_REG
    rsr     a15, EPC_7 /* W1 interrupted address configure as trigger address. */
    s32i    a15, a0, 0
    movi    a0,  WCL_CORE_1_WORLD_UPDATE_REG
    movi    a15, 0x1
    s32i    a15, a0, 0
    rsr     a13, EXCSAVE_7
    memw
    j       1f

_core_0_config:
    /* Need to configure World Controller for return to W1 */
    movi    a0,  WCL_CORE_0_WORLD_PREPARE_REG
    movi    a15, 0x2
    s32i    a15, a0, 0
    movi    a0,  WCL_CORE_0_WORLD_TRIGGER_ADDR_REG
    rsr     a15, EPC_7 /* W1 interrupted address configure as trigger address. */
    s32i    a15, a0, 0
    movi    a0,  WCL_CORE_0_WORLD_UPDATE_REG
    movi    a15, 0x1
    s32i    a15, a0, 0
    rsr     a13, EXCSAVE_7
    memw

1:
    /* Context save to W1 task stack */
    mov     a0, sp                          /* sp == a1 */
    addi    sp, sp, -XT_STK_FRMSZ           /* allocate interrupt stack frame */
    s32i    a0, sp, XT_STK_A1               /* save pre-interrupt SP */
    rsr     a0, EPS_7                       /* save interruptee's PS */
    s32i    a0, sp, XT_STK_PS
    rsr     a0, EPC_7                       /* save interruptee's PC */
    s32i    a0, sp, XT_STK_PC
    s32i    a13, sp, XT_STK_A0


    /* Save a12-13 in the stack frame as required by _w0_nmi_context_save. */
    /* Can be moved to _w0_nmi_context_save. */
    s32i    a12, a1, XT_STK_A12
    s32i    a13, a1, XT_STK_A13

    wsr     sp, EXCSAVE_7
    call0   _tee_context_save

    /* Also need to switch to intrerrupt stack here */
    movi    sp, _tee_intr_stack

    /* Set up PS for C, enable interrupts above this level and clear EXCM. */
    movi    a0, PS_INTLEVEL(7) | PS_UM | PS_WOE
    wsr     a0, PS
    rsync

    /* Parse the INTERRUPT_COREx_INTR_STATUS_0/1 to figure out the interrupt source.
     * Based on the interrupt source, look up in the dispatch table and call user ISR if any.
     * If multiple bits are set then MSB has highest priority.
     * *_INTR_STATUS_0/1 registers will be parsed in the order - *_0_REG, *_1_REG, *_2_REG
     * If no bit is set, restore the context and exit.
     */

_dispatch_c_isr:
    getcoreid   a13
    beqz        a13, _core_0_intr_check

    movi    a2, INTERRUPT_CORE1_INTR_STATUS_1_REG
    l32i    a2, a2, 0
    movi    a3, TEE_SECURE_INT_MASK_1
    and     a2, a2, a3
    movi    a5, 32
    bnez    a2, _which_c_isr

    movi    a2, INTERRUPT_CORE1_INTR_STATUS_2_REG
    l32i    a2, a2, 0
    movi    a3, TEE_SECURE_INT_MASK_2
    and     a2, a2, a3
    movi    a5, 64
    beqz    a2, _return_to_which_world   /* nothing to do */
    j       _which_c_isr


_core_0_intr_check:
    movi    a2, INTERRUPT_CORE0_INTR_STATUS_1_REG
    l32i    a2, a2, 0
    movi    a3, TEE_SECURE_INT_MASK_1
    and     a2, a2, a3
    movi    a5, 32
    bnez    a2, _which_c_isr

    movi    a2, INTERRUPT_CORE0_INTR_STATUS_2_REG
    l32i    a2, a2, 0
    movi    a3, TEE_SECURE_INT_MASK_2
    and     a2, a2, a3
    movi    a5, 64
    beqz    a2, _return_to_which_world   /* nothing to do */

_which_c_isr:
    extract_msb  a4, a2                     /* a4 = MSB of a2, a2 trashed */
    find_ms_setbit a3, a4, a3, 0            /* a3 = interrupt source number */
    add     a3, a3, a5
    get_percpu_entry_for a3, a12
    movi    a4, _xt_interrupt_table
    addx8   a3, a3, a4                      /* a3 = address of interrupt table entry */
    l32i    a4, a3, XIE_HANDLER             /* a4 = handler address */
    mov     a2, a6                          /* save in windowed reg */
    l32i    a6, a3, XIE_ARG                 /* a6 = handler arg */
    callx4  a4                              /* call handler */

    j       _dispatch_c_isr                 /* check for more interrupts */

_return_to_which_world:
    /* If returning to non-secure world, spill the window registers here. */
    getcoreid a13
    movi    a14, statustable_reg
    addx4   a14, a13, a14
    l32i    a15, a14, 0
    l32i    a15, a15, 0
    movi    a14, 0x1
    and     a15, a15, a14
    beqz    a15, _w0_nmi_context_restore  /* if not coming from W1, skip register spill */
    SPILL_ALL_WINDOWS                     /* place the live register windows there */

_w0_nmi_context_restore:
    rsr     a1, EXCSAVE_7
    call0   _tee_context_restore

_w0_xt_nmi_exit:
    /* Restore only level-specific regs (the rest were already restored) */
    l32i    a0, sp, XT_STK_PS               /* retrieve interruptee's PS */
    wsr     a0, EPS_7
    l32i    a0, sp, XT_STK_PC               /* retrieve interruptee's PC */
    wsr     a0, EPC_7
    rsync                                   /* ensure EPS and EPC written */
    l32i    a0, a1, XT_STK_A0
    l32i    sp, sp, XT_STK_A1               /* remove interrupt stack frame */
    rfi 7

    .section .WindowVectors.text, "ax"

/*
--------------------------------------------------------------------------------
Window Overflow Exception for Call4.

Invoked if a call[i] referenced a register (a4-a15)
that contains data from ancestor call[j];
call[j] had done a call4 to call[j+1].
On entry here:
    window rotated to call[j] start point;
        a0-a3 are registers to be saved;
        a4-a15 must be preserved;
        a5 is call[j+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org    0x0
    .global _WindowOverflow4
_WindowOverflow4:

    s32e    a0, a5, -16     /* save a0 to call[j+1]'s stack frame */
    s32e    a1, a5, -12     /* save a1 to call[j+1]'s stack frame */
    s32e    a2, a5,  -8     /* save a2 to call[j+1]'s stack frame */
    s32e    a3, a5,  -4     /* save a3 to call[j+1]'s stack frame */
    rfwo                    /* rotates back to call[i] position */

/*
--------------------------------------------------------------------------------
Window Underflow Exception for Call4

Invoked by RETW returning from call[i+1] to call[i]
where call[i]'s registers must be reloaded (not live in ARs);
where call[i] had done a call4 to call[i+1].
On entry here:
        window rotated to call[i] start point;
        a0-a3 are undefined, must be reloaded with call[i].reg[0..3];
        a4-a15 must be preserved (they are call[i+1].reg[0..11]);
        a5 is call[i+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org    0x40
    .global _WindowUnderflow4
_WindowUnderflow4:

    l32e    a0, a5, -16     /* restore a0 from call[i+1]'s stack frame */
    l32e    a1, a5, -12     /* restore a1 from call[i+1]'s stack frame */
    l32e    a2, a5,  -8     /* restore a2 from call[i+1]'s stack frame */
    l32e    a3, a5,  -4     /* restore a3 from call[i+1]'s stack frame */
    rfwu

/*
--------------------------------------------------------------------------------
Handle alloca exception generated by interruptee executing 'movsp'.
This uses space between the window vectors, so is essentially "free".
All interruptee's regs are intact except a0 which is saved in EXCSAVE_1,
and PS.EXCM has been set by the exception hardware (can't be interrupted).
The fact the alloca exception was taken means the registers associated with
the base-save area have been spilled and will be restored by the underflow
handler, so those 4 registers are available for scratch.
The code is optimized to avoid unaligned branches and minimize cache misses.
--------------------------------------------------------------------------------
*/

    .align  4
    .global _xt_alloca_exc
_xt_alloca_exc:

    rsr     a0, WINDOWBASE  /* grab WINDOWBASE before rotw changes it */
    rotw    -1              /* WINDOWBASE goes to a4, new a0-a3 are scratch */
    rsr     a2, PS
    extui   a3, a2, XCHAL_PS_OWB_SHIFT, XCHAL_PS_OWB_BITS
    xor     a3, a3, a4      /* bits changed from old to current windowbase */
    rsr     a4, EXCSAVE_1   /* restore original a0 (now in a4) */
    slli    a3, a3, XCHAL_PS_OWB_SHIFT
    xor     a2, a2, a3      /* flip changed bits in old window base */
    wsr     a2, PS          /* update PS.OWB to new window base */
    rsync

    _bbci.l a4, 31, _WindowUnderflow4
    rotw    -1              /* original a0 goes to a8 */
    _bbci.l a8, 30, _WindowUnderflow8
    rotw    -1
    j               _WindowUnderflow12

/*
--------------------------------------------------------------------------------
Window Overflow Exception for Call8

Invoked if a call[i] referenced a register (a4-a15)
that contains data from ancestor call[j];
call[j] had done a call8 to call[j+1].
On entry here:
    window rotated to call[j] start point;
        a0-a7 are registers to be saved;
        a8-a15 must be preserved;
        a9 is call[j+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org    0x80
    .global _WindowOverflow8
_WindowOverflow8:

    s32e    a0, a9, -16     /* save a0 to call[j+1]'s stack frame */
    l32e    a0, a1, -12     /* a0 <- call[j-1]'s sp
                               (used to find end of call[j]'s frame) */
    s32e    a1, a9, -12     /* save a1 to call[j+1]'s stack frame */
    s32e    a2, a9,  -8     /* save a2 to call[j+1]'s stack frame */
    s32e    a3, a9,  -4     /* save a3 to call[j+1]'s stack frame */
    s32e    a4, a0, -32     /* save a4 to call[j]'s stack frame */
    s32e    a5, a0, -28     /* save a5 to call[j]'s stack frame */
    s32e    a6, a0, -24     /* save a6 to call[j]'s stack frame */
    s32e    a7, a0, -20     /* save a7 to call[j]'s stack frame */
    rfwo                    /* rotates back to call[i] position */

/*
--------------------------------------------------------------------------------
Window Underflow Exception for Call8

Invoked by RETW returning from call[i+1] to call[i]
where call[i]'s registers must be reloaded (not live in ARs);
where call[i] had done a call8 to call[i+1].
On entry here:
        window rotated to call[i] start point;
        a0-a7 are undefined, must be reloaded with call[i].reg[0..7];
        a8-a15 must be preserved (they are call[i+1].reg[0..7]);
        a9 is call[i+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org    0xC0
    .global _WindowUnderflow8
_WindowUnderflow8:

    l32e    a0, a9, -16     /* restore a0 from call[i+1]'s stack frame */
    l32e    a1, a9, -12     /* restore a1 from call[i+1]'s stack frame */
    l32e    a2, a9,  -8     /* restore a2 from call[i+1]'s stack frame */
    l32e    a7, a1, -12     /* a7 <- call[i-1]'s sp
                               (used to find end of call[i]'s frame) */
    l32e    a3, a9,  -4     /* restore a3 from call[i+1]'s stack frame */
    l32e    a4, a7, -32     /* restore a4 from call[i]'s stack frame */
    l32e    a5, a7, -28     /* restore a5 from call[i]'s stack frame */
    l32e    a6, a7, -24     /* restore a6 from call[i]'s stack frame */
    l32e    a7, a7, -20     /* restore a7 from call[i]'s stack frame */
    rfwu

/*
--------------------------------------------------------------------------------
Window Overflow Exception for Call12

Invoked if a call[i] referenced a register (a4-a15)
that contains data from ancestor call[j];
call[j] had done a call12 to call[j+1].
On entry here:
    window rotated to call[j] start point;
        a0-a11 are registers to be saved;
        a12-a15 must be preserved;
        a13 is call[j+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org    0x100
    .global _WindowOverflow12
_WindowOverflow12:

    s32e    a0,  a13, -16   /* save a0 to call[j+1]'s stack frame */
    l32e    a0,  a1,  -12   /* a0 <- call[j-1]'s sp
                               (used to find end of call[j]'s frame) */
    s32e    a1,  a13, -12   /* save a1 to call[j+1]'s stack frame */
    s32e    a2,  a13,  -8   /* save a2 to call[j+1]'s stack frame */
    s32e    a3,  a13,  -4   /* save a3 to call[j+1]'s stack frame */
    s32e    a4,  a0,  -48   /* save a4 to end of call[j]'s stack frame */
    s32e    a5,  a0,  -44   /* save a5 to end of call[j]'s stack frame */
    s32e    a6,  a0,  -40   /* save a6 to end of call[j]'s stack frame */
    s32e    a7,  a0,  -36   /* save a7 to end of call[j]'s stack frame */
    s32e    a8,  a0,  -32   /* save a8 to end of call[j]'s stack frame */
    s32e    a9,  a0,  -28   /* save a9 to end of call[j]'s stack frame */
    s32e    a10, a0,  -24   /* save a10 to end of call[j]'s stack frame */
    s32e    a11, a0,  -20   /* save a11 to end of call[j]'s stack frame */
    rfwo                    /* rotates back to call[i] position */

/*
--------------------------------------------------------------------------------
Window Underflow Exception for Call12

Invoked by RETW returning from call[i+1] to call[i]
where call[i]'s registers must be reloaded (not live in ARs);
where call[i] had done a call12 to call[i+1].
On entry here:
        window rotated to call[i] start point;
        a0-a11 are undefined, must be reloaded with call[i].reg[0..11];
        a12-a15 must be preserved (they are call[i+1].reg[0..3]);
        a13 is call[i+1]'s stack pointer.
--------------------------------------------------------------------------------
*/

    .org 0x140
    .global _WindowUnderflow12
_WindowUnderflow12:

    l32e    a0,  a13, -16   /* restore a0 from call[i+1]'s stack frame */
    l32e    a1,  a13, -12   /* restore a1 from call[i+1]'s stack frame */
    l32e    a2,  a13,  -8   /* restore a2 from call[i+1]'s stack frame */
    l32e    a11, a1,  -12   /* a11 <- call[i-1]'s sp
                               (used to find end of call[i]'s frame) */
    l32e    a3,  a13,  -4   /* restore a3 from call[i+1]'s stack frame */
    l32e    a4,  a11, -48   /* restore a4 from end of call[i]'s stack frame */
    l32e    a5,  a11, -44   /* restore a5 from end of call[i]'s stack frame */
    l32e    a6,  a11, -40   /* restore a6 from end of call[i]'s stack frame */
    l32e    a7,  a11, -36   /* restore a7 from end of call[i]'s stack frame */
    l32e    a8,  a11, -32   /* restore a8 from end of call[i]'s stack frame */
    l32e    a9,  a11, -28   /* restore a9 from end of call[i]'s stack frame */
    l32e    a10, a11, -24   /* restore a10 from end of call[i]'s stack frame */
    l32e    a11, a11, -20   /* restore a11 from end of call[i]'s stack frame */
    rfwu

/*
--------------------------------------------------------------------------------
Kernel Exception (including Level 1 Interrupt from kernel mode).
--------------------------------------------------------------------------------
*/
   .begin      literal_prefix .KernelExceptionVector
   .section    .KernelExceptionVector.text, "ax"
   .global     _KernelExceptionVector
   .align      4

 _KernelExceptionVector:
      ill /* not used, crashes if called */

     .end        literal_prefix

/*
--------------------------------------------------------------------------------
User Exception (including Level 1 Interrupt from user mode).
User Exception defined in TEE used to trap non-secure world(W1) interrupt while
Core is in secure world(W0). After saving the secure world context, core will
jump to non-secure world to handle the interrupt. After completing the interrupt
handling core will return to this handler in secure world. After restoring the
secure world context control will return to the point of interruption in regular
execution.
--------------------------------------------------------------------------------
*/

    .begin      literal_prefix .UserExceptionVector
    .section    .UserExceptionVector.text, "ax"
    .global     _UserExceptionVector
    .type       _UserExceptionVector,@function
    .align      4

_UserExceptionVector:
    wsr  a0, EXCSAVE_1
    wsr  a1, EXCSAVE_2
    call0  _xt_user_exc    /* user exception handler */
    /* never returns here - call0 is used as a jump */

    .end        literal_prefix

/*
-------------------------------------------------------------------------------
  Level 1 interrupt dispatch. Assumes stack frame has not been allocated yet.
-------------------------------------------------------------------------------
*/

    .section .text,"ax"
    .global     _w0_lowint1_context_restore
    .type       _w0_xt_lowint1,@function
    .align      4

/*
--------------------------------------------------------------------------------
User Exception handler in secure world.
--------------------------------------------------------------------------------
*/

    .type       _xt_user_exc,@function
    .align      4

_xt_user_exc:

    /* If level 1 interrupt then jump to the dispatcher */
    rsr     a0, EXCCAUSE
    beqi    a0, EXCCAUSE_LEVEL1INTERRUPT, _w0_xt_lowint1

    call0   _xt_panic

_w0_xt_lowint1:

    getcoreid   a1
    beqz        a1, _core0_w0_xt_lowint1

    /* Disable Secure interrupt (NMI) */
    movi    a0, WCL_CORE_1_NMI_MASK_CANCLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0

    movi    a0, _w0_lowint1_exit
    movi    a1, WCL_CORE_1_NMI_MASK_TRIGGER_ADDR_REG
    s32i    a0, a1, 0

    movi    a0, WCL_CORE_1_NMI_MASK_DISABLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0
    memw

    movi    a0, WCL_CORE_1_NMI_MASK_ENABLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0

    rsr     a1, EXCSAVE_2

    /* Context save to W0 task stack */
    mov     a0, sp                          /* sp == a1 */
    addi    sp, sp, -XT_STK_FRMSZ           /* allocate interrupt stack frame */
    s32i    a0, sp, XT_STK_A1               /* save pre-interrupt SP */
    rsr     a0, PS                          /* save interruptee's PS */
    s32i    a0, sp, XT_STK_PS
    rsr     a0, EPC_1                       /* save interruptee's PC */
    s32i    a0, sp, XT_STK_PC
    rsr     a0, EXCSAVE_1                   /* save interruptee's a0 */
    s32i    a0, sp, XT_STK_A0

    /* Save a12-13 in the stack frame as required by _xt_context_save. */
    s32i    a12, a1, XT_STK_A12
    s32i    a13, a1, XT_STK_A13

    /* Save the secure world stack pointer in secure memory region */
    movi    a12, _sp_save_area
    s32i    sp, a12, 0

    call0   _tee_context_save

    /* World Controler configuration for h2l switch. */
    movi    a0, WCL_CORE_1_WORLD_PREPARE_REG
    movi    a1, 0x2
    s32i    a1, a0, 0
    movi    a0, WCL_CORE_1_WORLD_TRIGGER_ADDR_REG
    /* a2 = esp_tee_app_config.ns_int_handler */
    movi    a2, esp_tee_app_config
    l32i    a2, a2, ESP_TEE_CFG_OFFS_NS_INTR_HANDLER
    s32i    a2, a0, 0
    movi    a0, WCL_CORE_1_WORLD_UPDATE_REG
    movi    a1, 0x1
    s32i    a1, a0, 0
    memw
    j       3f

_core0_w0_xt_lowint1:

    /* Disable Secure interrupt (NMI) */
    movi    a0, WCL_CORE_0_NMI_MASK_CANCLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0

    movi    a0, _w0_lowint1_exit
    movi    a1, WCL_CORE_0_NMI_MASK_TRIGGER_ADDR_REG
    s32i    a0, a1, 0

    movi    a0, WCL_CORE_0_NMI_MASK_DISABLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0
    memw

    movi    a0, WCL_CORE_0_NMI_MASK_ENABLE_REG
    movi    a1, 0xFFFFFFFF
    s32i    a1, a0, 0

    rsr     a1, EXCSAVE_2

    /* Context save to W0 task stack */
    mov     a0, sp                          /* sp == a1 */
    addi    sp, sp, -XT_STK_FRMSZ           /* allocate interrupt stack frame */
    s32i    a0, sp, XT_STK_A1               /* save pre-interrupt SP */
    rsr     a0, PS                          /* save interruptee's PS */
    s32i    a0, sp, XT_STK_PS
    rsr     a0, EPC_1                       /* save interruptee's PC */
    s32i    a0, sp, XT_STK_PC
    rsr     a0, EXCSAVE_1                   /* save interruptee's a0 */
    s32i    a0, sp, XT_STK_A0

    /* Save a12-13 in the stack frame as required by _xt_context_save. */
    s32i    a12, a1, XT_STK_A12
    s32i    a13, a1, XT_STK_A13

    /* Save the secure world stack pointer in secure memory region */
    movi    a12, _sp_save_area
    s32i    sp, a12, 0

    call0   _tee_context_save

    /* World Controler configuration for h2l switch. */
    movi    a0, WCL_CORE_0_WORLD_PREPARE_REG
    movi    a1, 0x2
    s32i    a1, a0, 0
    movi    a0, WCL_CORE_0_WORLD_TRIGGER_ADDR_REG
    /* a2 = esp_tee_app_config.ns_int_handler */
    movi    a2, esp_tee_app_config
    l32i    a2, a2, ESP_TEE_CFG_OFFS_NS_INTR_HANDLER
    s32i    a2, a0, 0
    movi    a0, WCL_CORE_0_WORLD_UPDATE_REG
    movi    a1, 0x1
    s32i    a1, a0, 0
    memw

3:

    /* Also need to switch to non-secure interrupted stack here */
    movi    a0, w1_sp
    l32i    a0, a0, 0
    mov     sp, a0

    /* _tee_xt_lowint1 assumes that EXCSAVE_1 has the stack pointer
     * Write non-secure stack pointer to EXCSAVE_1
     */
    wsr     sp, EXCSAVE_1

    /* call0 esp_tee_app_config.ns_int_handler */
    callx0  a2

_w0_lowint1_context_restore:

    memw
    movi a14, 0x50000000
    movi a15, 0
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    addi a15, a15, 1
    s32i a15, a14, 0
    l32i a15, a14, 0
    memw

    /* Retrive saved SP */
    movi    a1, _sp_save_area
    l32i    a1, a1, 0

    l32i    a0, sp, XT_STK_A0
    wsr     a0, EXCSAVE_1                   /* retrieve interruptee's A0 */

    call0   _tee_context_restore

    /* Restore only level-specific regs (the rest were already restored) */
    l32i    a0, sp, XT_STK_PS               /* retrieve interruptee's PS */
    wsr     a0, PS
    l32i    a0, sp, XT_STK_PC               /* retrieve interruptee's PC */
    wsr     a0, EPC_1
    l32i    a0,  a1, XT_STK_A0              /* XT_STK_EXIT */
    l32i    sp, sp, XT_STK_A1               /* remove interrupt stack frame */
    rsync                                   /* ensure EPS and EPC written */
_w0_lowint1_exit:
    rfe

 /*
 --------------------------------------------------------------------------------
   Panic handler.
   Should be reached by call0 (preferable) or jump only. If call0, a0 says where
   from. If on simulator, display panic message and abort, else loop indefinitely.
 --------------------------------------------------------------------------------
 */

     .section .text,"ax"
     .global tee_panic_handler

     .global     _xt_panic
     .type       _xt_panic,@function
     .align      4
     .literal_position
     .align      4

 _xt_panic:
     /* Allocate exception frame and save minimal context. */
     mov     a0, sp
     addi    sp, sp, -XT_STK_FRMSZ
     s32i    a0, sp, XT_STK_A1
     #if XCHAL_HAVE_WINDOWED
     s32e    a0, sp, -12                     /* for debug backtrace */
     #endif
     rsr     a0, PS                          /* save interruptee's PS */
     s32i    a0, sp, XT_STK_PS
     rsr     a0, EPC_1                       /* save interruptee's PC */
     s32i    a0, sp, XT_STK_PC
     #if XCHAL_HAVE_WINDOWED
     s32e    a0, sp, -16                     /* for debug backtrace */
     #endif
     s32i    a12, sp, XT_STK_A12             /* _xt_context_save requires A12- */
     s32i    a13, sp, XT_STK_A13             /* A13 to have already been saved */
     call0   _tee_context_save

     /* Save exc cause and vaddr into exception frame */
     rsr     a0, EXCCAUSE
     s32i    a0, sp, XT_STK_EXCCAUSE
     rsr     a0, EXCVADDR
     s32i    a0, sp, XT_STK_EXCVADDR

     /* _xt_context_save seems to save the current a0, but we need the interuptees a0. Fix this. */
     rsr     a0, EXCSAVE_1                   /* save interruptee's a0 */

     s32i    a0, sp, XT_STK_A0

     /* Set up PS for C, disable all interrupts except NMI and debug, and clear EXCM. */
     movi    a0, PS_INTLEVEL(XCHAL_DEBUGLEVEL - 2) | PS_UM | PS_WOE
     wsr     a0, PS

     //Call panic handler
     mov     a6,sp
     call4 tee_panic_from_exc

     ret

/*
--------------------------------------------------------------------------------
Double Exception.
Double exceptions are not a normal occurrence. They indicate a bug of some kind.
--------------------------------------------------------------------------------
*/

    .begin      literal_prefix .DoubleExceptionVector
    .section    .DoubleExceptionVector.text, "ax"
    .global     _DoubleExceptionVector
    .align      4

_DoubleExceptionVector:

    #if XCHAL_HAVE_DEBUG
    break   1, 4                            /* unhandled double exception */
    #endif
    movi    a0,PANIC_RSN_DOUBLEEXCEPTION
    wsr     a0,EXCCAUSE
    call0   _xt_panic                       /* does not return */
    rfde                                    /* make a0 point here not later */

    .end        literal_prefix
