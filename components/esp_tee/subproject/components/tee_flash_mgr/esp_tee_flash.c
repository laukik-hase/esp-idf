/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <sys/queue.h>

#include "hal/mmu_ll.h"
#include "hal/cache_hal.h"
#include "hal/mmu_hal.h"
#include "hal/efuse_hal.h"

#include "esp_cpu.h"
#include "esp_err.h"
#include "soc/soc_caps.h"

#include "esp_rom_spiflash.h"
#include "esp_rom_sys.h"

#include "bootloader_utility_tee.h"
#include "bootloader_flash_priv.h"
#include "esp_tee_ota_utils.h"

#include "esp_tee.h"
#include "esp_tee_flash.h"
#include "sdkconfig.h"

#ifdef CONFIG_IDF_TARGET_ESP32S3
#include "permc_ll.h"
#endif

static __attribute__((unused)) const char *TAG = "esp_tee_flash";

/* TODO: Need to reserve last 3 MMU blocks for TEE,
 *       IDF app should not use them
 * MMU: the third and second blocks from the last
 *      are used for esp_tee_flash_mmap,
 *      the last block for esp_tee_flash_read
 */
#define MMU_BLOCK_0_VADDR    (SOC_DROM_LOW)
#define MMAP_MMU_TOTAL_SIZE  (DRAM0_CACHE_ADDRESS_HIGH - DRAM0_CACHE_ADDRESS_LOW)
#define MMU_END_VADDR        (MMU_BLOCK_0_VADDR + MMAP_MMU_TOTAL_SIZE)

#define MMU_BLOCK_L_2_VADDR  (MMU_END_VADDR - 3 * SPI_FLASH_MMU_PAGE_SIZE)
#define MMU_BLOCK_L_VADDR    (MMU_END_VADDR - 1 * SPI_FLASH_MMU_PAGE_SIZE)
#define MMAP_MMU_TEE_SIZE    (2 * SPI_FLASH_MMU_PAGE_SIZE)

#define ALIGN_UP_TO_MMU_PAGE_SIZE(addr)      (((addr) + (SOC_MMU_PAGE_SIZE) - 1) & ~((SOC_MMU_PAGE_SIZE) - 1))
#define ALIGN_DOWN_TO_MMU_PAGE_SIZE(addr)    ((addr) & ~((SOC_MMU_PAGE_SIZE) - 1))

#ifdef CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH
#define IS_ENCRYPTION_VIRTUAL (!efuse_hal_flash_encryption_enabled())
#else
#define IS_ENCRYPTION_VIRTUAL 0
#endif

#if CONFIG_IDF_TARGET_ESP32S3
#define LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr)    tee_flash_lock_reg_if_addr_in_prot_range(dest_addr, true)
#define UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr)  tee_flash_lock_reg_if_addr_in_prot_range(dest_addr, false)
#else
/* TODO: Flash permission control is yet to be implemented on RISC-V */
#define LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr)    (void)(dest_addr)
#define UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr)  (void)(dest_addr)
#endif

// Structure containing the valid flash address range for flash operations through TEE
typedef struct {
    uint32_t tee_active_start_paddr;
    uint32_t tee_active_end_paddr;
#ifdef CONFIG_IDF_TARGET_ESP32S3
    uint32_t flash_pms_a1_start_paddr;
    uint32_t flash_pms_a1_end_paddr;
#else
    uint32_t tee_0_start_paddr;
    uint32_t tee_0_end_paddr;
    uint32_t tee_1_start_paddr;
    uint32_t tee_1_end_paddr;
    uint32_t tee_otadata_start_paddr;
    uint32_t tee_otadata_end_paddr;
    uint32_t tee_secure_storage_start_paddr;
    uint32_t tee_secure_storage_end_paddr;
#endif
} tee_flash_protect_info_t;

static tee_flash_protect_info_t tee_prot_ctx;

// esp_tee can mmap only one partition at a time
static bool is_tee_flash_mmapped;

// Required for esp_tee_flash_munmap()
static uint32_t current_mapped_size;

// Current esp_tee mapping (ab)used for esp_tee_flash_read()
static uint32_t current_read_mapping = UINT32_MAX;

// Running non-secure app partition
static esp_partition_info_t ns_running;

// List storing all the partition table entries
typedef struct _partition_list {
    SLIST_ENTRY(_partition_list) next;
    esp_partition_info_t partition;
} partition_list_t;

SLIST_HEAD(partition_list, _partition_list) partition_table_list;

extern void spi_common_set_dummy_output(esp_rom_spiflash_read_mode_t mode);
extern void spi_dummy_len_fix(uint8_t spi, uint8_t freqdiv);

/* NOTE: This function should be called before calling esp_rom flash APIs.
 * It configures the flash parameters correctly as required by the ROM flash APIs
 */
static void setup_flash_config_for_rom_api(void)
{
    uint32_t freqdiv = 0;

#if CONFIG_ESPTOOLPY_FLASHFREQ_80M && !CONFIG_ESPTOOLPY_OCT_FLASH
    freqdiv = 1;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_80M && CONFIG_ESPTOOLPY_OCT_FLASH
    freqdiv = 2;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_40M
    freqdiv = 2;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_26M
    freqdiv = 3;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_20M
    freqdiv = 4;
#elif CONFIG_ESPTOOLPY_FLASHFREQ_120M
    freqdiv = 2;
#endif

    esp_rom_spiflash_read_mode_t read_mode;
#if CONFIG_ESPTOOLPY_FLASHMODE_QIO
    read_mode = ESP_ROM_SPIFLASH_QIO_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_QOUT
    read_mode = ESP_ROM_SPIFLASH_QOUT_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_DIO
    read_mode = ESP_ROM_SPIFLASH_DIO_MODE;
#elif CONFIG_ESPTOOLPY_FLASHMODE_DOUT
    read_mode = ESP_ROM_SPIFLASH_DOUT_MODE;
#elif CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_STR
    read_mode = ESP_ROM_SPIFLASH_OPI_STR_MODE;
#elif CONFIG_ESPTOOLPY_FLASH_SAMPLE_MODE_DTR
    read_mode = ESP_ROM_SPIFLASH_OPI_DTR_MODE;
#endif

    spi_dummy_len_fix(1, freqdiv);
    spi_common_set_dummy_output(read_mode);
    esp_rom_spiflash_config_clk(freqdiv, 1);

#if !CONFIG_ESPTOOLPY_OCT_FLASH
    esp_rom_spiflash_config_readmode(read_mode);
#endif
}

/* TODO: [IDF-8268] As `esp_err.h` header is available
 * in TEE, we can have service calls directly return the
 * common ESP_ERR_X error codes for improving the error
 * propagation and handling.
 */
static esp_err_t spi_to_esp_err(esp_rom_spiflash_result_t r)
{
    switch (r) {
    case ESP_ROM_SPIFLASH_RESULT_OK:
        return ESP_OK;
    default:
        return ESP_FAIL;
    }
}

static partition_list_t *create_partition_entry(const esp_partition_info_t* partition_info)
{
    partition_list_t *partition_entry = calloc(1, sizeof(partition_list_t));
    assert(partition_entry != NULL);
    memcpy(&partition_entry->partition, partition_info, sizeof(esp_partition_info_t));
    return partition_entry;
}

static int get_partition_table(void)
{
    if (SLIST_EMPTY(&partition_table_list)) {
        const esp_partition_info_t *partition_table = esp_tee_flash_mmap(ESP_PARTITION_TABLE_OFFSET, ESP_PARTITION_TABLE_MAX_LEN);
        if (partition_table == NULL) {
            ESP_LOGE(TAG, "esp_tee_flash_mmap failed!");
            return -1;
        }

        int num_partitions = 0;
        if (esp_partition_table_verify(partition_table, false, &num_partitions) != 0) {
            ESP_LOGE(TAG, "Partition table verification failed!");
            return -1;
        }

        SLIST_INIT(&partition_table_list);

        for (size_t num_parts = 0; num_parts < ESP_PARTITION_TABLE_MAX_ENTRIES; num_parts++) {
            const esp_partition_info_t *part = &partition_table[num_parts];
            if (part->type == PART_TYPE_END && part->subtype == PART_SUBTYPE_END) {
                break;
            }
            partition_list_t *partition = create_partition_entry(part);
            SLIST_INSERT_HEAD(&partition_table_list, partition, next);
        }
        esp_tee_flash_munmap(partition_table);
    }

    return 0;
}

esp_err_t esp_tee_flash_setup_prot_ctx(uint8_t tee_boot_part)
{
    static bool is_first_call = true;

    if (is_first_call) {
#if CONFIG_IDF_TARGET_ESP32S3
        /* Flash PMS Area 1 boundaries */
        size_t flash_pms_a1_size;
        permc_ll_flash_cache_get_split_line(PERMC_SPLIT_LINE_1, &tee_prot_ctx.flash_pms_a1_start_paddr, &flash_pms_a1_size);
        tee_prot_ctx.flash_pms_a1_end_paddr = tee_prot_ctx.flash_pms_a1_start_paddr + (flash_pms_a1_size * FLASH_BLOCK_SIZE);

        /* TEE active partition boundaries */
        esp_partition_info_t tee_active_info = {};
        if (esp_tee_flash_find_partition(PART_TYPE_TEE, tee_boot_part, NULL, &tee_active_info) != 0) {
            ESP_LOGE(TAG, "Failed to find the current TEE partition info!");
            return ESP_FAIL;
        }

        tee_prot_ctx.tee_active_start_paddr = tee_active_info.pos.offset;
        tee_prot_ctx.tee_active_end_paddr = tee_active_info.pos.offset + tee_active_info.pos.size;
#else
        /* NOTE: Fetch the partition table and record TEE partitions range. */
        if (get_partition_table() != 0) {
            return -1;
        }
        partition_list_t *partition_entry;

        SLIST_FOREACH(partition_entry, &partition_table_list, next) {
            uint32_t start_addr = partition_entry->partition.pos.offset;
            uint32_t end_addr = start_addr + partition_entry->partition.pos.size;
            switch (partition_entry->partition.type) {
                case PART_TYPE_TEE:
                    if (partition_entry->partition.subtype == PART_SUBTYPE_TEE_0) {
                        tee_prot_ctx.tee_0_start_paddr = start_addr;
                        tee_prot_ctx.tee_0_end_paddr = end_addr;
                    } else if (partition_entry->partition.subtype == PART_SUBTYPE_TEE_1) {
                        tee_prot_ctx.tee_1_start_paddr = start_addr;
                        tee_prot_ctx.tee_1_end_paddr = end_addr;
                    }
                    if (partition_entry->partition.subtype == tee_boot_part) {
                        tee_prot_ctx.tee_active_start_paddr = start_addr;
                        tee_prot_ctx.tee_active_end_paddr = end_addr;
                    }
                    break;
                case PART_TYPE_DATA:
                    if (partition_entry->partition.subtype == PART_SUBTYPE_DATA_TEE_OTA) {
                        tee_prot_ctx.tee_otadata_start_paddr = start_addr;
                        tee_prot_ctx.tee_otadata_end_paddr = end_addr;
                    } else if (partition_entry->partition.subtype == PART_SUBTYPE_DATA_TEE_SEC_STORAGE) {
                        tee_prot_ctx.tee_secure_storage_start_paddr = start_addr;
                        tee_prot_ctx.tee_secure_storage_end_paddr = end_addr;
                    }
                    break;
             }
      }
#endif
	    is_first_call = false;
    }

    return ESP_OK;
}

uint32_t esp_tee_flash_mmap_get_free_pages(void)
{
    return (MMAP_MMU_TEE_SIZE / SPI_FLASH_MMU_PAGE_SIZE);
}

const void *esp_tee_flash_mmap(uint32_t src_paddr, uint32_t size)
{
    if (is_tee_flash_mmapped) {
        ESP_LOGE(TAG, "tried to esp_tee_flash_mmap twice");
        return NULL; /* can't map twice */
    }

    if (size > MMAP_MMU_TEE_SIZE) {
        ESP_LOGE(TAG, "esp_tee_flash_mmap excess size %x", size);
        return NULL;
    }

    uint32_t src_paddr_aligned = src_paddr & MMU_FLASH_MASK;
    //The addr is aligned, so we add the mask off length to the size, to make sure the corresponding buses are enabled.
    uint32_t size_after_paddr_aligned = (src_paddr - src_paddr_aligned) + size;
    /**
     * @note 1
     * Will add here a check to make sure the vaddr is on read-only and executable buses, since we use others for psram
     * Now simply check if it's valid vaddr, didn't check if it's readable, writable or executable.
     * TODO: IDF-4710
     */
    if (mmu_ll_check_valid_ext_vaddr_region(0, MMU_BLOCK_L_2_VADDR, size_after_paddr_aligned, MMU_VADDR_DATA | MMU_VADDR_INSTRUCTION) == 0) {
        ESP_LOGE(TAG, "vaddr not valid");
        return NULL;
    }

    cache_hal_invalidate_addr(MMU_BLOCK_L_2_VADDR, MMAP_MMU_TEE_SIZE);

    //---------------Do mapping------------------------
    ESP_LOGD(TAG, "rodata starts from paddr=0x%08x, size=0x%x, will be mapped to vaddr=0x%08x", src_paddr, size, MMU_BLOCK_L_2_VADDR);
    /**
     * This hal won't return error, it assumes the inputs are valid. The related check should be done in `esp_tee_flash_mmap()`.
     * See above comments (note 1) about IDF-4710
     */
    uint32_t actual_mapped_len = 0;
    mmu_hal_map_region(0, MMU_TARGET_FLASH0, MMU_BLOCK_L_2_VADDR, src_paddr_aligned, size_after_paddr_aligned, &actual_mapped_len);
    ESP_LOGD(TAG, "after mapping, starting from paddr=0x%08x and vaddr=0x%08x, (0x%x) 0x%x bytes are mapped", src_paddr_aligned, MMU_BLOCK_L_2_VADDR, size_after_paddr_aligned, actual_mapped_len);

    /**
     * If after mapping, your code stucks, it possibly means that some of the buses are not enabled, check `cache_ll_l1_enable_bus()`
     * For now, keep this unchanged.
     */

    is_tee_flash_mmapped = true;
    current_mapped_size = actual_mapped_len;

    return (void *)(MMU_BLOCK_L_2_VADDR + (src_paddr - src_paddr_aligned));
}

void esp_tee_flash_munmap(const void *mapping)
{
    if (is_tee_flash_mmapped)  {
        mmu_hal_unmap_region(0, MMU_BLOCK_L_2_VADDR, current_mapped_size);

        is_tee_flash_mmapped = false;
        current_mapped_size = 0;
        current_read_mapping = UINT32_MAX;
    }
}

int esp_tee_flash_find_partition(uint8_t type, uint8_t subtype, const char *label, esp_partition_info_t *dest_ptr)
{
    /* NOTE: Fetch the partition table */
    if (dest_ptr == NULL || get_partition_table() != 0) {
        return -1;
    }
    partition_list_t *partition_entry;

    SLIST_FOREACH(partition_entry, &partition_table_list, next) {
        if (partition_entry->partition.type == type && partition_entry->partition.subtype == subtype) {
            if (label == NULL || !memcmp(label, partition_entry->partition.label, strnlen(label, sizeof(partition_entry->partition.label)))) {
                memcpy(dest_ptr, &partition_entry->partition, sizeof(esp_partition_info_t));
                return 0;
            }
        }
    }
    return -1;
}

esp_err_t esp_tee_flash_get_part_info_for_addr(uint32_t paddr, esp_partition_info_t *part_info)
{
    if (part_info == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (get_partition_table() != 0) {
        return ESP_FAIL;
    }

    partition_list_t *partition_entry;
    SLIST_FOREACH(partition_entry, &partition_table_list, next) {
        uint32_t start_addr = partition_entry->partition.pos.offset;
        uint32_t end_addr = start_addr + partition_entry->partition.pos.size;
        if (paddr >= start_addr && paddr < end_addr) {
            memcpy(part_info, &partition_entry->partition, sizeof(esp_partition_info_t));
            return ESP_OK;
        }
    }

    return ESP_ERR_NOT_FOUND;
}

esp_err_t esp_tee_flash_set_running_ns_partition(uint32_t paddr)
{
    return esp_tee_flash_get_part_info_for_addr(paddr, &ns_running);
}

esp_partition_info_t *esp_tee_flash_get_running_ns_partition(void)
{
    return &ns_running;
}

static int esp_tee_flash_read_allow_decrypt(size_t src_addr, void *dest, size_t size)
{
    uint32_t *dest_words = (uint32_t *)dest;
    uint32_t actual_mapped_len = 0;

    for (size_t word = 0; word < size / 4; word++) {
        uint32_t word_src = src_addr + word * 4;      /* Read this offset from flash */
        uint32_t map_at = word_src & MMU_FLASH_MASK;  /* Map this 64KB block from flash */
        uint32_t *map_ptr;

        /* Move the 64KB mmu mapping window to fit map_at */
        if (map_at != current_read_mapping) {
            //---------------Invalidating entries at to-be-mapped v_addr------------------------
            cache_hal_invalidate_addr(MMU_BLOCK_L_VADDR, SPI_FLASH_MMU_PAGE_SIZE);

            //---------------Do mapping------------------------
            ESP_LOGD(TAG, "mmu set block paddr=0x%08x (was 0x%08x)", map_at, current_read_mapping);

            actual_mapped_len = 0;
            mmu_hal_map_region(0, MMU_TARGET_FLASH0, MMU_BLOCK_L_VADDR, map_at, SPI_FLASH_MMU_PAGE_SIZE - 1, &actual_mapped_len);
            current_read_mapping = map_at;
        }
        map_ptr = (uint32_t *)(MMU_BLOCK_L_VADDR + (word_src - map_at));
        dest_words[word] = *map_ptr;
    }

    //---------------Do unmapping------------------------
    mmu_hal_unmap_region(0, MMU_BLOCK_L_VADDR, actual_mapped_len);
    current_read_mapping = UINT32_MAX;

    return 0;
}

#if CONFIG_IDF_TARGET_ESP32S3

static void tee_flash_lock_reg_if_addr_in_prot_range(size_t dest_addr, bool lock)
{
    if (lock) {
        permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_NONE);
    } else {
        permc_ll_flash_spi1_set_perm(PERMC_AREA_1, PERMC_ACCESS_ALL);
    }
}

/* NOTE: Setting up one-time workaround for esp_rom_spiflash_read API */
static int rom_spiflash_read_workaround(void)
{
    static bool is_first_call = true;
    if (is_first_call) {
        uint8_t buf[0x04] = {[0 ... 3] = 0xFF};
        uint32_t wr_paddr = tee_prot_ctx.flash_pms_a1_end_paddr - sizeof(buf);

        UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(wr_paddr);

        cache_hal_suspend(CACHE_TYPE_ALL);
        int ret = esp_rom_spiflash_write(wr_paddr, (uint32_t *)buf, sizeof(buf));
        cache_hal_resume(CACHE_TYPE_ALL);

        LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(wr_paddr);
        is_first_call = false;
        return ret;
    }

    return 0;
}
#endif

bool tee_addr_in_allowed_range(size_t dest_addr)
{
#if CONFIG_IDF_TARGET_ESP32S3
    /* NOTE: Address lies in the flash PMS area 1 region but not in the active TEE partition */
    return ((dest_addr >= tee_prot_ctx.flash_pms_a1_start_paddr) && (dest_addr < tee_prot_ctx.flash_pms_a1_end_paddr)) &&
           ((dest_addr < tee_prot_ctx.tee_active_start_paddr) || dest_addr >= (tee_prot_ctx.tee_active_end_paddr));
#else
    return ((dest_addr < tee_prot_ctx.tee_active_start_paddr) || dest_addr >= (tee_prot_ctx.tee_active_end_paddr));
#endif
}

#if CONFIG_IDF_TARGET_ESP32C6
bool tee_addr_in_protected_prange(size_t dest_addr)
{
    return (((dest_addr >= tee_prot_ctx.tee_0_start_paddr) && (dest_addr < tee_prot_ctx.tee_0_end_paddr)) ||
            ((dest_addr >= tee_prot_ctx.tee_1_start_paddr) && (dest_addr < tee_prot_ctx.tee_1_end_paddr)) ||
            ((dest_addr >= tee_prot_ctx.tee_otadata_start_paddr) && (dest_addr < tee_prot_ctx.tee_otadata_end_paddr)) ||
            ((dest_addr >= tee_prot_ctx.tee_secure_storage_start_paddr) && (dest_addr < tee_prot_ctx.tee_secure_storage_end_paddr))
           );
}
#endif

bool tee_addr_in_protected_vrange(size_t dest_addr)
{
    extern uint32_t _tee_xip_data_start, _tee_xip_text_end;

    const uint32_t s_drom_resv_start = ALIGN_DOWN_TO_MMU_PAGE_SIZE((uint32_t)&_tee_xip_data_start);
    const uint32_t s_irom_resv_end = ALIGN_UP_TO_MMU_PAGE_SIZE((uint32_t)&_tee_xip_text_end);

    bool prot_reg1_chk = (dest_addr >= s_drom_resv_start) && (dest_addr <= s_irom_resv_end);
    bool prot_reg2_chk = (dest_addr >= MMU_BLOCK_L_2_VADDR) && (dest_addr <= MMU_END_VADDR);

    return (prot_reg1_chk || prot_reg2_chk);
}

static int esp_tee_flash_read_no_decrypt(size_t src_addr, void *dest, size_t size)
{
    esp_rom_spiflash_result_t rc = ESP_ROM_SPIFLASH_RESULT_OK;

#if CONFIG_IDF_TARGET_ESP32S3
    rom_spiflash_read_workaround();
    setup_flash_config_for_rom_api();
#endif

    UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(src_addr);

    cache_hal_suspend(CACHE_TYPE_ALL);
    rc = esp_rom_spiflash_read(src_addr, (uint32_t *)dest, size);
    cache_hal_resume(CACHE_TYPE_ALL);

    LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(src_addr);

    return spi_to_esp_err(rc);
}

int esp_tee_flash_read(size_t src_addr, void *dest, size_t size, bool read_decrypted)
{
    if ((src_addr & 3) || (size & 3) || ((intptr_t)dest & 3)) {
        ESP_LOGE(TAG, "%s - src_addr / size / dest is not 4-byte aligned", __func__);
        return -1;
    }

    /* TODO: For attestation, we will need to read a part of the active TEE partition (the image header) */
    // if (!tee_addr_in_allowed_range(src_addr)) {
    //     ESP_LOGE(TAG, "%s - Address out of permissible range!", __func__);
    //     return -1;
    // }

    if (read_decrypted) {
        return esp_tee_flash_read_allow_decrypt(src_addr, dest, size);
    } else {
        return esp_tee_flash_read_no_decrypt(src_addr, dest, size);
    }
}

int esp_tee_flash_write(size_t dest_addr, void *src, size_t size, bool write_encrypted)
{
    size_t alignment = write_encrypted ? 32 : 4;

    if ((dest_addr % alignment != 0) || (size % alignment != 0)) {
        ESP_LOGE(TAG, "%s - dest_addr / size not %d-byte aligned", __func__, alignment);
        return -1;
    }

    if (((intptr_t)src % 4) != 0) {
        ESP_LOGE(TAG, "%s - src is not 4 byte aligned", __func__);
        return -1;
    }

    if (!tee_addr_in_allowed_range(dest_addr)) {
        ESP_LOGE(TAG, "%s - Address out of permissible range!", __func__);
        return -1;
    }

    esp_rom_spiflash_result_t rc = ESP_ROM_SPIFLASH_RESULT_OK;

    setup_flash_config_for_rom_api();
    UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr);

    cache_hal_suspend(CACHE_TYPE_ALL);
    if (write_encrypted && !IS_ENCRYPTION_VIRTUAL) {
        rc = esp_rom_spiflash_write_encrypted(dest_addr, src, size);
    } else {
        rc = esp_rom_spiflash_write(dest_addr, src, size);
    }
    cache_hal_resume(CACHE_TYPE_ALL);

    LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(dest_addr);

    return spi_to_esp_err(rc);
}

int esp_tee_flash_erase_range(size_t start_addr, size_t size)
{
    if (start_addr % FLASH_SECTOR_SIZE != 0 || size % FLASH_SECTOR_SIZE != 0) {
        ESP_LOGE(TAG, "%s - start_addr / size is not sector-size aligned", __func__);
        return -1;
    }

    if (!tee_addr_in_allowed_range(start_addr)) {
        ESP_LOGE(TAG, "%s - Address out of permissible range!", __func__);
        return -1;
    }

    size_t start = start_addr / FLASH_SECTOR_SIZE;
    size_t end = start + size / FLASH_SECTOR_SIZE;
    const size_t sectors_per_block = FLASH_BLOCK_SIZE / FLASH_SECTOR_SIZE;

    esp_rom_spiflash_result_t rc = ESP_ROM_SPIFLASH_RESULT_OK;

    setup_flash_config_for_rom_api();
    UNLOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(start_addr);

    cache_hal_suspend(CACHE_TYPE_ALL);
    for (size_t sector = start; sector != end && rc == ESP_ROM_SPIFLASH_RESULT_OK; ) {
        if (sector % sectors_per_block == 0 && end - sector >= sectors_per_block) {
            rc = esp_rom_spiflash_erase_block(sector / sectors_per_block);
            sector += sectors_per_block;
        } else {
            rc = esp_rom_spiflash_erase_sector(sector);
            ++sector;
        }
    }
    cache_hal_resume(CACHE_TYPE_ALL);

    LOCK_FLASH_REG_IF_ADDR_IN_PROT_RANGE(start_addr);

    return spi_to_esp_err(rc);
}

/* NOTE: Re-definition of weak symbols */
esp_err_t esp_tee_ota_utils_write_tee_otadata_sector(esp_tee_ota_select_entry_t *tee_otadata, uint32_t offset)
{
    esp_err_t err = ESP_FAIL;

    if (tee_otadata == NULL) {
        err = ESP_ERR_INVALID_ARG;
        goto exit;
    }

    int ret = esp_tee_flash_erase_range(offset, FLASH_SECTOR_SIZE);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to erase otadata sector");
        goto exit;
    }

    bool write_encrypted = efuse_hal_flash_encryption_enabled();
    ret = esp_tee_flash_write(offset, tee_otadata, sizeof(esp_tee_ota_select_entry_t), write_encrypted);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to write otadata sector");
        goto exit;
    }
    err = ESP_OK;

exit:
    return err;
}

esp_err_t esp_tee_ota_utils_read_tee_otadata(const esp_partition_pos_t *tee_ota_info, esp_tee_ota_select_entry_t *two_otadata)
{
    esp_err_t err = ESP_FAIL;

    if (tee_ota_info == NULL || two_otadata == NULL) {
        err = ESP_ERR_INVALID_ARG;
        goto exit;
    }

    if (tee_ota_info->offset == 0) {
        err = ESP_ERR_NOT_FOUND;
        goto exit;
    }

    if (tee_ota_info->size < 2 * FLASH_SECTOR_SIZE) {
        err = ESP_ERR_INVALID_SIZE;
        goto exit;
    }

    int ret = esp_tee_flash_read(tee_ota_info->offset, &two_otadata[0], sizeof(esp_tee_ota_select_entry_t), true);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to read first otadata sector");
        goto exit;
    }

    ret = esp_tee_flash_read(tee_ota_info->offset + FLASH_SECTOR_SIZE, &two_otadata[1], sizeof(esp_tee_ota_select_entry_t), true);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to read second otadata sector");
        goto exit;
    }
    err = ESP_OK;

exit:
    return err;
}

esp_err_t esp_tee_ota_utils_verify_image(esp_image_load_mode_t mode, const esp_partition_pos_t *part, esp_image_metadata_t *data)
{
    return esp_tee_flash_image_verify(mode, part, data);
}
