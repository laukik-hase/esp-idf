/*
 * SPDX-FileCopyrightText: 2015-2021 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "esp_tee.h"
#include "esp_memory_utils.h"  // for esp_ptr_byte_accessible

//print number of bytes per line for tee_log_buffer_hex
#define BYTES_PER_LINE 16

void esp_log_buffer_hex_internal(const char *tag, const void *buffer, uint16_t buff_len, uint16_t level)
{
    if (buff_len == 0) {
        return;
    }
    char temp_buffer[BYTES_PER_LINE + 3]; //for not-byte-accessible memory
    const char *ptr_line;
    int bytes_cur_line;

    do {
        if (buff_len > BYTES_PER_LINE) {
            bytes_cur_line = BYTES_PER_LINE;
        } else {
            bytes_cur_line = buff_len;
        }
        if (!esp_ptr_byte_accessible(buffer)) {
            //use memcpy to get around alignment issue
            memcpy(temp_buffer, buffer, (bytes_cur_line + 3) / 4 * 4);
            ptr_line = temp_buffer;
        } else {
            ptr_line = buffer;
        }

        switch (level) {
            case ESP_LOG_ERROR:
                esp_rom_printf(LOG_COLOR_E);
                break;
            case ESP_LOG_WARN:
                esp_rom_printf(LOG_COLOR_W);
                break;
            case ESP_LOG_INFO:
                esp_rom_printf(LOG_COLOR_I);
                break;
            default:
                break;
        }
        esp_rom_printf("H (%" PRIu32 ") %s: ", esp_log_early_timestamp(), tag);
        for (int i = 0; i < bytes_cur_line; i ++) {
            esp_rom_printf("%02x ", ptr_line[i]);
        }
        esp_rom_printf(LOG_RESET_COLOR"\n");

        buffer += bytes_cur_line;
        buff_len -= bytes_cur_line;
    } while (buff_len);
}
