/*
 * SPDX-FileCopyrightText: 2020-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "esp_tee.h"
#include "esp_tee_pms_int.h"
#include "esp_cpu.h"
#include "rom/rtc.h"
#include "esp_rom_uart.h"

void __assert_func(const char *file, int line, const char *func, const char *expr)
{
    tee_printf("Assert failed in %s, %s:%d (%s)\r\n", func, file, line, expr);
    while (1) {
    }
}

void abort(void)
{
#if !CONFIG_ESP_SYSTEM_PANIC_SILENT_REBOOT
    tee_printf("abort() was called at PC 0x%08x\r\n", (intptr_t)__builtin_return_address(0) - 3);
#endif
    while (1) {
    }
}

/**
 * Secure World panic handler.
 */
void tee_panic_handler(void *frame)
{
    /* TBD: Currently just wait for the WDT reset.*/
    tee_printf("Panic handler: wait for WDT reset...\n");
    while (1);
}

static void panic_print_registers(const void *f, int core)
{
    XtExcFrame *frame = (XtExcFrame *) f;
    int *regs = (int *)frame;
    (void)regs;

    const char *sdesc[] = {
        "PC      ", "PS      ", "A0      ", "A1      ", "A2      ", "A3      ", "A4      ", "A5      ",
        "A6      ", "A7      ", "A8      ", "A9      ", "A10     ", "A11     ", "A12     ", "A13     ",
        "A14     ", "A15     ", "SAR     ", "EXCCAUSE", "EXCVADDR", "LBEG    ", "LEND    ", "LCOUNT  "
    };

    tee_printf("Core %d register dump:", core);

    for (int x = 0; x < 24; x += 4) {
        tee_printf("\r\n");
        for (int y = 0; y < 4; y++) {
            if (sdesc[x + y][0] != 0) {
                tee_printf("%s: 0x%08x  ", sdesc[x + y], regs[x + y + 1]);
            }
        }
    }
}

void esp_tee_isr(void *args)
{
    // CPU context is saved on task's stack,
    // Currently, we are on secure service stack.
    // If the CPU context is needed, the task's stack is saved in EXCSAVE_7
    uint32_t frame;
    RSR(EXCSAVE_7, frame);

    int fault_core = esp_cpu_get_core_id();

    esp_tee_int_t intr = esp_tee_get_int_status(fault_core);
    tee_printf("\n=================================================\n");
    tee_printf("Non-secure exception occurred on Core %d:\n", fault_core);
    tee_printf("Guru Meditation Error: Illegal %s access: Fault addr: 0x%x\n", esp_tee_int_type_to_str(intr), esp_tee_get_fault_addr(fault_core, intr));
    esp_tee_clear_and_reenable_int(fault_core, intr);
    tee_printf("=================================================\n");
    panic_print_registers((const void *)frame, esp_cpu_get_core_id());
    tee_printf("\n");

    esp_rom_uart_flush_tx(CONFIG_ESP_CONSOLE_UART_NUM);

    software_reset();
}
