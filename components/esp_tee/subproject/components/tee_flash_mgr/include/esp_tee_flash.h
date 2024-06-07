/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>

#include "esp_err.h"
#include "esp_flash_partitions.h"
#include "esp_image_format.h"

/**
 * @brief Setup the context holding the permissible address ranges for flash operations through TEE
 *
 * @param tee_boot_part Active TEE partition
 *
 * @return esp_err_t ESP_OK: no error; ESP_FAIL otherwise.
 */
esp_err_t esp_tee_flash_setup_prot_ctx(uint8_t tee_boot_part);

/**
 * @brief Get number of free pages
 *
 * @return Number of free pages
 */
uint32_t esp_tee_flash_mmap_get_free_pages(void);

/**
 * @brief Map a region of flash to data memory
 *
 * @important In esp_tee code, only one region can be esp_tee_flash_mmaped at once.
 *            The previous region must be esp_tee_flash_munmapped before another region is mapped.
 *
 * Call esp_tee_flash_munmap once for each successful call to esp_tee_flash_mmap.
 *
 * @param offset - Starting flash offset to map to memory.
 * @param length - Length of data to map.
 *
 * @return Pointer to mapped data memory (at src_addr), or NULL
 * if an allocation error occured.
 */
const void *esp_tee_flash_mmap(uint32_t src_paddr, uint32_t size);

/**
 * @brief Unmap a previously mapped region of flash
 *
 * Call esp_tee_flash_munmap once for each successful call to esp_tee_flash_mmap.
 */
void esp_tee_flash_munmap(const void *mapping);

/**
 * @brief Get the partition table entry of a partition to be found,
 *        given its type, subtype and label
 *        If label is NULL, the first partition with matching type and
 *        subtype is returned.
 *
 * @param type      Partition type
 * @param subtype   Partition subtype
 * @param label     Partition label
 * @param dest_ptr  Pointer to where the the partition table entry of
 *                  the requested partition is to be copied
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_flash_find_partition(uint8_t type, uint8_t subtype, const char *label, esp_partition_info_t *dest_ptr);

/**
 * @brief Get the partition table entry of a partition to be found,
 *        given an address present within its range
 *
 * @param paddr     Physical address
 * @param part_info Pointer to where the the partition table entry of
 *                  the found partition is to be copied
 *
 * @return esp_err_t ESP_OK: no error;
 *                   ESP_ERR_NO_INVALID_ARG: part_info is NULL;
 *                   ESP_ERR_NOT_FOUND: No partition found for the given paddr;
 *                   ESP_FAIL otherwise.
 */
esp_err_t esp_tee_flash_get_part_info_for_addr(uint32_t paddr, esp_partition_info_t *part_info);

/**
 * @brief Set the running non-secure app partition as per the argument given by the bootloader
 *
 * @param paddr      Physical address within the running non-secure app partition's range
 *
 * @return esp_err_t ESP_OK: no error; otherwise refer esp_tee_flash_get_part_info_for_addr() error codes
 */
esp_err_t esp_tee_flash_set_running_ns_partition(uint32_t paddr);

/**
 * @brief Fetch the running non-secure app partition
 *
 * @return esp_partition_info_t*  Partition table entry for the running non-secure app partition
 */
esp_partition_info_t *esp_tee_flash_get_running_ns_partition(void);

/**
 * @brief  Read data from Flash.
 *
 * @note If flash encryption is enabled, data on flash
 *       WILL BE decrypted transparently as part of the read.
 *
 * @note All of src, dest and size have to be 4-byte aligned.
 *
 * @param  src             source address of the data in Flash.
 * @param  dest            pointer to the destination buffer
 * @param  size            length of data
 * @param  read_decrypted  If true and flash encryption is enabled,
 *                         data on flash will be decrypted transparently
 *                         as part of the read.
 *
 * @return int   0: no error; -1 otherwise.
 */
int esp_tee_flash_read(size_t src_addr, void *dest, size_t size, bool read_decrypted);

/**
 * @brief  Write data to Flash.
 *
 * @note All of dest_addr, src and size have to be 4-byte aligned.
 *       If write_encrypted is set, dest_addr and size must be 32-byte aligned.
 *
 * @note In TEE, when write_encrypted == true, the src buffer is encrypted in place.
 *
 * @param  dest_addr        Destination address to write in flash
 * @param  src              Pointer to the data to write to flash
 * @param  size             Length of data in bytes.
 * @param  write_encrypted  If true and flash encryption is enabled,
 *                          data will be written encrypted on flash.
 *
 * @return int        0: no error; -1 otherwise.
 */
int esp_tee_flash_write(size_t dest_addr, void *src, size_t size, bool write_encrypted);

/**
 * @brief  Erase the Flash range.
 *
 * @param  start_addr  start addr to erase, should be sector aligned
 * @param  size        length to erase, should be sector aligned.
 *
 * @return int         0: no error; -1 otherwise.
 */
int esp_tee_flash_erase_range(size_t start_addr, size_t size);

/**
 * @brief Verify an app image.
 *
 * If encryption is enabled, data will be transparently decrypted.
 *
 * @param mode Mode of operation (verify or silent verify).
 * @param part Partition to load the app from.
 * @param[inout] data Pointer to the image metadata structure which is be filled in by this function.
 *                    'start_addr' member should be set (to the start address of the image.)
 *                    Other fields will all be initialised by this function.
 *
 * Image validation checks:
 * - Magic byte.
 * - Partition smaller than 16MB.
 * - All segments & image fit in partition.
 * - 8 bit image checksum is valid.
 * - SHA-256 of image is valid (if image has this appended).
 * - (Signature) if signature verification is enabled.
 *
 * @return int         0: no error; -1 otherwise.
 */
int esp_tee_flash_image_verify(esp_image_load_mode_t mode, const esp_partition_pos_t *part, esp_image_metadata_t *data);

/**
 * @brief Check if given address is in TEE flash virtual address space.
 *
 * @param dest_addr address to be check.
 *
 * @return bool   true: address in range; false otherwise.
 */
bool tee_addr_in_protected_vrange(size_t dest_addr);

#if CONFIG_IDF_TARGET_ESP32C6
/**
 * @brief Check if given address is in TEE flash physical address space.
 *
 * @param dest_addr address to be check.
 *
 * @return bool   true: address in range; false otherwise.
 */
bool tee_addr_in_protected_prange(size_t dest_addr);
#endif
