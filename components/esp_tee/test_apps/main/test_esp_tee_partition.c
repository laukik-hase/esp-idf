/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>

#include "unity.h"
#include "esp_log.h"

#include "esp_flash_partitions.h"
#include "esp_image_format.h"
#include "spi_flash_mmap.h"
#include "esp_partition.h"

#include "esp_tee.h"
#include "secure_service_num.h"

#define TEST_PART_LABEL      "flash_test"
#define TEST_PART_EWR_CYCLES (48)

static  __attribute__((unused)) const char *TAG = "test_esp_tee_partition";

DRAM_ATTR uint32_t buf_r[256] = {0};
DRAM_ATTR const uint32_t buf_w[256] = {[0 ... 255] = 0xDEADC0DE};

static const esp_partition_t *get_test_data_partition(void)
{
    const esp_partition_t *result = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_UNDEFINED, TEST_PART_LABEL);
    TEST_ASSERT_NOT_NULL(result); /* means partition table set wrong */
    return result;
}

static uint32_t round_up_to_page_size(uint32_t bytes) {
    uint32_t pages = (bytes + SPI_FLASH_SEC_SIZE - 1) / SPI_FLASH_SEC_SIZE;
    return pages * SPI_FLASH_SEC_SIZE;
}

static void test_tee_erase_write_read_cycle(uint32_t part_offset)
{
    uint32_t val = UINT32_MAX;

    val = esp_tee_service_call(3, SS_ESP_TEE_FLASH_ERASE_RANGE, part_offset, round_up_to_page_size(sizeof(buf_w)));
    TEST_ASSERT_EQUAL_UINT32(0, val);

    val = esp_tee_service_call(5, SS_ESP_TEE_FLASH_WRITE, part_offset, buf_w, sizeof(buf_w), false);
    TEST_ASSERT_EQUAL_UINT32(0, val);

    memset(buf_r, 0x00, sizeof(buf_r));

    val = esp_tee_service_call(5, SS_ESP_TEE_FLASH_READ, part_offset, buf_r, sizeof(buf_r), true);
    TEST_ASSERT_EQUAL_UINT32(0, val);

    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(buf_r, buf_w, sizeof(buf_r), "TEE flash write verification");
}

TEST_CASE("Test flash erase-write-read multiple cycles from TEE side", "[esp_tee][flash]")
{
    const esp_partition_t *test_part = get_test_data_partition();
    TEST_ASSERT_NOT_NULL(test_part);

    uint32_t offset = test_part->address;
    for (uint32_t i = 0; i < TEST_PART_EWR_CYCLES; i++) {
        offset ^= (1 << 12);
        test_tee_erase_write_read_cycle(offset);
    }
}

TEST_CASE("Test flash find and verify partition from TEE side", "[esp_tee][flash]")
{
    esp_partition_info_t tee = {};
    uint32_t val = esp_tee_service_call(5, SS_ESP_TEE_FLASH_FIND_PARTITION, ESP_PARTITION_TYPE_TEE, ESP_PARTITION_SUBTYPE_TEE_TW, NULL, &tee);
    TEST_ASSERT_EQUAL_UINT32(0, val);

    esp_image_metadata_t tee_metadata = {};
    val = esp_tee_service_call(4, SS_ESP_TEE_FLASH_IMAGE_VERIFY, ESP_IMAGE_VERIFY, &tee.pos, &tee_metadata);
    TEST_ASSERT_EQUAL_UINT32(0, val);
}
