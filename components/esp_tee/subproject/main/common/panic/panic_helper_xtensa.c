/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>

#include "esp_tee.h"
#include "esp_private/panic_reason.h"

#include "esp_attr.h"
#include "esp_cpu.h"
#include "esp_memory_utils.h"
#include "esp_cpu_utils.h"

#define tee_panic_print(format, ...) esp_rom_printf(DRAM_STR(format), ##__VA_ARGS__)

typedef struct {
    uint32_t pc;            /* PC of the current frame */
    uint32_t sp;            /* SP of the current frame */
    uint32_t next_pc;       /* PC of the current frame's caller */
    const void *exc_frame;  /* Pointer to the full frame data structure, if applicable */
} tee_backtrace_frame_t;

static bool tee_backtrace_get_next_frame(tee_backtrace_frame_t *frame)
{
    //Use frame(i-1)'s BS area located below frame(i)'s sp to get frame(i-1)'s sp and frame(i-2)'s pc
    void *base_save = (void *)frame->sp;     //Base save area consists of 4 words under SP
    frame->pc = frame->next_pc;
    frame->next_pc = *((uint32_t *)(base_save - 16));     //If next_pc = 0, indicates frame(i-1) is the last frame on the stack
    frame->sp =  *((uint32_t *)(base_save - 12));

    //Return true if both sp and pc of frame(i-1) are sane, false otherwise
    return (esp_stack_ptr_is_sane(frame->sp) && esp_ptr_executable((void *)esp_cpu_process_stack_pc(frame->pc)));
}

static void print_entry(uint32_t pc, uint32_t sp)
{
    tee_panic_print(" 0x%08X:0x%08X", pc, sp);
}

static int tee_backtrace_print_from_frame(int depth, const tee_backtrace_frame_t *frame)
{
    // Check arguments
    if (depth <= 0) {
        return -1;
    }

    // Initialize stk_frame with first frame of stack
    tee_backtrace_frame_t stk_frame = { 0 };
    memcpy(&stk_frame, frame, sizeof(tee_backtrace_frame_t));

    tee_panic_print("\r\n\r\nBacktrace:");
    print_entry(esp_cpu_process_stack_pc(stk_frame.pc), stk_frame.sp);

    // Check if first frame is valid
    bool corrupted = !(esp_stack_ptr_is_sane(stk_frame.sp) &&
                       (esp_ptr_executable((void *)esp_cpu_process_stack_pc(stk_frame.pc)) ||
                        /* Ignore the first corrupted PC in case of InstrFetchProhibited */
                        (stk_frame.exc_frame && ((XtExcFrame *)stk_frame.exc_frame)->exccause == EXCCAUSE_INSTR_PROHIBITED)));

    uint32_t i = (depth <= 0) ? INT32_MAX : depth;
    while (i-- > 0 && stk_frame.next_pc != 0 && !corrupted) {
        if (!tee_backtrace_get_next_frame(&stk_frame)) {    //Get previous stack frame
            corrupted = true;
        }
        print_entry(esp_cpu_process_stack_pc(stk_frame.pc), stk_frame.sp);
    }

    // Print backtrace termination marker
    int ret = 0;
    if (corrupted) {
        tee_panic_print(" |<-CORRUPTED");
        ret =  -1;
    } else if (stk_frame.next_pc != 0) {    //Backtrace continues
        tee_panic_print(" |<-CONTINUES");
    }
    tee_panic_print("\r\n\r\n");
    return ret;
}

void panic_print_backtrace(const void *f, int depth)
{
    XtExcFrame *xt_frame = (XtExcFrame *) f;
    tee_backtrace_frame_t frame = {.pc = xt_frame->pc, .sp = xt_frame->a1, .next_pc = xt_frame->a0, .exc_frame = xt_frame};
    tee_backtrace_print_from_frame(100, &frame);
}

void panic_print_registers(const void *f, int core)
{
    XtExcFrame *frame = (XtExcFrame *) f;
    int *regs = (int *)frame;
    (void)regs;

    const char *sdesc[] = {
        "PC      ", "PS      ", "A0      ", "A1      ", "A2      ", "A3      ", "A4      ", "A5      ",
        "A6      ", "A7      ", "A8      ", "A9      ", "A10     ", "A11     ", "A12     ", "A13     ",
        "A14     ", "A15     ", "SAR     ", "EXCCAUSE", "EXCVADDR", "LBEG    ", "LEND    ", "LCOUNT  "
    };

    tee_panic_print("\nCore %d register dump:", core);

    for (int x = 0; x < 24; x += 4) {
        tee_panic_print("\r\n");
        for (int y = 0; y < 4; y++) {
            if (sdesc[x + y][0] != 0) {
                tee_panic_print("%s: 0x%08x  ", sdesc[x + y], regs[x + y + 1]);
            }
        }
    }
}

void panic_print_exccause(const void *f, int core)
{
    XtExcFrame *frame = (XtExcFrame *) f;

    static const char *reason[] = {
        "IllegalInstruction", "Syscall", "InstructionFetchError", "LoadStoreError",
        "Level1Interrupt", "Alloca", "IntegerDivideByZero", "PCValue",
        "Privileged", "LoadStoreAlignment", "res", "res",
        "InstrPDAddrError", "LoadStorePIFDataError", "InstrPIFAddrError", "LoadStorePIFAddrError",
        "InstTLBMiss", "InstTLBMultiHit", "InstFetchPrivilege", "res",
        "InstrFetchProhibited", "res", "res", "res",
        "LoadStoreTLBMiss", "LoadStoreTLBMultihit", "LoadStorePrivilege", "res",
        "LoadProhibited", "StoreProhibited", "res", "res",
        "Cp0Dis", "Cp1Dis", "Cp2Dis", "Cp3Dis",
        "Cp4Dis", "Cp5Dis", "Cp6Dis", "Cp7Dis"
    };

    const char *rsn = NULL;
    if (frame->exccause < (sizeof(reason) / sizeof(char *))) {
        rsn = (reason[frame->exccause]);
    } else {
        rsn = "Unknown";
    }

    const char *desc = "Exception was unhandled.";
    const void *addr = ((void *) ((XtExcFrame *) frame)->pc);

    tee_panic_print("Guru Meditation Error: Core %d panic'ed (%s). %s\n", core, rsn, desc);
    tee_panic_print("Fault addr: %p\n", addr);
}

void panic_print_isrcause(const void *f, int core)
{
    XtExcFrame *frame = (XtExcFrame *) f;

    //Please keep in sync with PANIC_RSN_* defines
    static const char *pseudo_reason[] = {
        "Unknown reason",
        "Unhandled debug exception",
        "Double exception",
        "Unhandled kernel exception",
        "Coprocessor exception",
        "Interrupt wdt timeout on CPU0",
        "Interrupt wdt timeout on CPU1",
        "Cache disabled but cached memory region accessed",
    };

    const char *rsn = pseudo_reason[0];
    if (frame->exccause <= PANIC_RSN_MAX) {
        rsn = pseudo_reason[frame->exccause];
    }

    const char *desc = "Exception was unhandled.";
    const void *addr = ((void *) ((XtExcFrame *) frame)->pc);

    tee_panic_print("Guru Meditation Error: Core %d panic'ed (%s). %s\n", core, rsn, desc);
    tee_panic_print("Fault addr: %p\n", addr);
}
