/*
 * SPDX-FileCopyrightText: 2020-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include "esp_tee.h"
#include "esp_attr.h"
#include "esp_rom_sys.h"
#include "esp_rom_uart.h"
#include "panic_helper.h"

#define tee_panic_print(format, ...) esp_rom_printf(DRAM_STR(format), ##__VA_ARGS__)

void __assert_func(const char *file, int line, const char *func, const char *expr)
{
    tee_panic_print("Assert failed in %s, %s:%d (%s)\r\n", func, file, line, expr);
    tee_panic_print("\n\n");

    esp_rom_uart_flush_tx(CONFIG_ESP_CONSOLE_UART_NUM);
    esp_rom_software_reset_system();
    while (1);
}

void abort(void)
{
#if !CONFIG_ESP_SYSTEM_PANIC_SILENT_REBOOT
    tee_panic_print("abort() was called at PC 0x%08x\r\n\n", (intptr_t)__builtin_return_address(0) - 3);
    tee_panic_print("\n\n");
#endif

    esp_rom_uart_flush_tx(CONFIG_ESP_CONSOLE_UART_NUM);
    esp_rom_software_reset_system();
    while (1);
}

/* Secure World panic handler */
void tee_panic_handler(void *frame)
{
    int fault_core = esp_cpu_get_core_id();

    tee_panic_print("\n=================================================\n");
    tee_panic_print("Secure exception occurred on Core %d\n", fault_core);
    panic_print_exccause((const void *)frame, fault_core);
    tee_panic_print("=================================================\n");

    panic_print_registers((const void *)frame, fault_core);
    tee_panic_print("\n");
    panic_print_backtrace((const void *)frame, 100);
    tee_panic_print("\n");
    tee_panic_print("Rebooting...\r\n\n");

    esp_rom_uart_flush_tx(CONFIG_ESP_CONSOLE_UART_NUM);
    esp_rom_software_reset_system();
}

/* TODO: IDF-7817, Is this routine required for ESP32C6 also? */
#if CONFIG_IDF_TARGET_ESP32S3
#include "esp_tee_pms_int.h"

void esp_tee_isr(void *args)
{
    // CPU context is saved on task's stack,
    // Currently, we are on secure service stack.
    // If the CPU context is needed, the task's stack is saved in EXCSAVE_7
    uint32_t frame;
    RSR(EXCSAVE_7, frame);

    int fault_core = esp_cpu_get_core_id();

    esp_tee_int_t intr = esp_tee_get_int_status(fault_core);
    tee_panic_print("\n=================================================\n");
    tee_panic_print("Non-secure exception occurred on Core %d\n", fault_core);
    tee_panic_print("Guru Meditation Error: Core %d panic'ed (Illegal %s access). ", fault_core, esp_tee_int_type_to_str(intr));
    tee_panic_print("Exception was unhandled.\n");
    tee_panic_print("Fault addr: 0x%x\n", esp_tee_get_fault_addr(fault_core, intr));
    esp_tee_clear_and_reenable_int(fault_core, intr);
    tee_panic_print("=================================================\n");
    panic_print_registers((const void *)frame, fault_core);
    tee_panic_print("\n");

    esp_rom_uart_flush_tx(CONFIG_ESP_CONSOLE_UART_NUM);
    esp_rom_software_reset_system();
}
#endif
