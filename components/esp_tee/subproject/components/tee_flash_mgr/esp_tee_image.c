/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>

#include "esp_err.h"

#include "bootloader_flash_priv.h"
#include "bootloader_utility.h"
#include "esp_image_format.h"

#include "esp_tee.h"
#include "esp_tee_flash.h"
#include "sdkconfig.h"

inline uint32_t bootloader_mmap_get_free_pages(void)
{
    return esp_tee_flash_mmap_get_free_pages();
}

inline const void *bootloader_mmap(uint32_t src_addr, uint32_t size)
{
    return esp_tee_flash_mmap(src_addr, size);
}

inline void bootloader_munmap(const void *mapping)
{
    return esp_tee_flash_munmap(mapping);
}

inline esp_err_t bootloader_flash_read(size_t src_addr, void *dest, size_t size, bool allow_decrypt)
{
    return esp_tee_flash_read(src_addr, dest, size, allow_decrypt);
}

inline void bootloader_debug_buffer(const void *buffer, size_t length, const char *label)
{
    (void) buffer; // unused
    (void) length; // unused
    (void) label;  // unused
    return;
}

int esp_tee_flash_image_verify(esp_image_load_mode_t mode, const esp_partition_pos_t *part, esp_image_metadata_t *data)
{
    return (esp_image_verify(mode, part, data) == ESP_OK) ? 0 : -1;
}
