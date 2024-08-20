/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdarg.h>
#include "secure_service_num.h"
#include "esp_flash.h"
#include "spi_flash_chip_generic.h"
#include "hal/sha_types.h"
#include "hal/sha_hal.h"
#include "hal/mmu_types.h"
#include "esp_tee.h"
#include "esp_err.h"
#include "esp_hmac.h"
#include "esp_efuse.h"
#include "esp_random.h"
#include "soc/soc_caps.h"
#include "esp_rom_spiflash.h"
#include "hal/wdt_hal.h"

typedef struct {
    uint8_t key_bytes;
    volatile uint8_t key_in_hardware; /* This variable is used for fault injection checks, so marked volatile to avoid optimisation */
    uint8_t key[32];
} esp_aes_context;

typedef enum {
    ESP_SHA1_STATE_INIT,
    ESP_SHA1_STATE_IN_PROCESS
} esp_sha1_state;

typedef enum {
    ESP_SHA256_STATE_INIT,
    ESP_SHA256_STATE_IN_PROCESS
} esp_sha256_state;

typedef enum {
    ESP_SHA512_STATE_INIT,
    ESP_SHA512_STATE_IN_PROCESS
} esp_sha512_state;

typedef struct {
    uint32_t total[2];          /*!< number of bytes processed  */
    uint32_t state[5];          /*!< intermediate digest state  */
    unsigned char buffer[64];   /*!< data block being processed */
    int first_block;            /*!< if first then true else false */
    esp_sha_type mode;
    esp_sha1_state sha_state;
} esp_sha1_context;

typedef struct {
    uint32_t total[2];          /*!< number of bytes processed  */
    uint32_t state[8];          /*!< intermediate digest state  */
    unsigned char buffer[64];   /*!< data block being processed */
    int first_block;           /*!< if first then true, else false */
    esp_sha_type mode;
    esp_sha256_state sha_state;
} esp_sha256_context;

typedef struct {
    uint64_t total[2];          /*!< number of bytes processed  */
    uint64_t state[8];          /*!< intermediate digest state  */
    unsigned char buffer[128];  /*!< data block being processed */
    int first_block;
    esp_sha_type mode;
    uint32_t t_val;             /*!< t_val for 512/t mode */
    esp_sha512_state sha_state;
} esp_sha512_context;

int __wrap_esp_aes_crypt_cbc(esp_aes_context *ctx,
                             int mode,
                             size_t length,
                             unsigned char iv[16],
                             const unsigned char *input,
                             unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_CBC, ctx, mode, length, iv, input, output);
}

int __wrap_esp_aes_crypt_ctr(esp_aes_context *ctx,
                             size_t length,
                             size_t *nc_off,
                             unsigned char nonce_counter[16],
                             unsigned char stream_block[16],
                             const unsigned char *input,
                             unsigned char *output )
{
    return esp_tee_service_call(8, SS_ESP_AES_CRYPT_CTR, ctx, length, nc_off, nonce_counter, stream_block, input, output);
}

int __wrap_esp_aes_crypt_cfb8(esp_aes_context *ctx,
                              int mode,
                              size_t length,
                              unsigned char iv[16],
                              const unsigned char *input,
                              unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_CFB8, ctx,
                                mode, length, iv, input, output);
}

int __wrap_esp_aes_crypt_cfb128(esp_aes_context *ctx,
                                int mode,
                                size_t length,
                                size_t *iv_off,
                                unsigned char iv[16],
                                const unsigned char *input,
                                unsigned char *output )
{
    return esp_tee_service_call(8, SS_ESP_AES_CRYPT_CFB128, (uint32_t)ctx,
                                mode, length, iv_off, iv, (uint32_t)input, (uint32_t)output);
}

int __wrap_esp_aes_crypt_ofb(esp_aes_context *ctx,
                             size_t length,
                             size_t *iv_off,
                             unsigned char iv[16],
                             const unsigned char *input,
                             unsigned char *output )
{
    return esp_tee_service_call(7, SS_ESP_AES_CRYPT_OFB, (uint32_t)ctx, length,
                                iv_off, iv, (uint32_t)input, (uint32_t)output);
}

int __wrap_esp_aes_crypt_ecb(esp_aes_context *ctx,
                             int mode,
                             const unsigned char input[16],
                             unsigned char output[16] )
{
    return esp_tee_service_call(5, SS_ESP_AES_CRYPT_ECB,
                                (uint32_t)ctx, (uint32_t)mode,
                                (uint32_t)input, (uint32_t)output);
}

void __wrap_esp_rom_route_intr_matrix(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    esp_tee_service_call(4, SS_ESP_ROM_ROUTE_INTR_MATRIX, cpu_no, model_num, intr_num);
}

void __wrap_esp_sha_write_digest_state(esp_sha_type sha_type, void *digest_state)
{
    esp_tee_service_call(3, SS_ESP_SHA_WRITE_DIGEST_STATE, sha_type, digest_state);
}

int __wrap_esp_sha_dma(esp_sha_type sha_type, const void *input, uint32_t ilen,
                       const void *buf, uint32_t buf_len, bool is_first_block)
{
    return esp_tee_service_call(7, SS_ESP_SHA_DMA, sha_type, input, ilen, buf, buf_len, is_first_block);
}

void __wrap_esp_sha_read_digest_state(esp_sha_type sha_type, void *digest_state)
{
    esp_tee_service_call(3, SS_ESP_SHA_READ_DIGEST_STATE, sha_type, digest_state);
}

void __wrap_esp_sha(esp_sha_type sha_type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    esp_tee_service_call(5, SS_ESP_SHA,
                         (uint32_t)sha_type, (uint32_t)input,
                         (uint32_t)ilen, (uint32_t)output);
}

#if SOC_SHA_SUPPORT_SHA512
int __wrap_esp_sha_512_t_init_hash(uint16_t t)
{
    return esp_tee_service_call(2, SS_ESP_SHA_512_T_INIT_HASH, (uint16_t)t);
}
#endif

esp_err_t __wrap_esp_tee_hmac_calculate(hmac_key_id_t key_id,
                                        esp_sha_type sha_type,
                                        const void *message,
                                        size_t message_len,
                                        uint8_t *hmac)
{
    return esp_tee_service_call(6, SS_ESP_TEE_HMAC_CALCULATE, (uint32_t)key_id, (uint32_t)sha_type,
                                (uint32_t)message, (uint32_t)message_len,
                                (uint32_t)hmac);
}

int __real_esp_random(void);
void __real_esp_fill_random(void *buf, size_t len);

/* TODO: Service calls for fetching random numbers add
 * unnecessary privilege-level switches as the RNG peripheral
 * is yet to be protected for both ESP32-S3 and ESP32-C6.
 */
uint32_t __wrap_esp_random(void)
{
    // return esp_tee_service_call(1, SS_ESP_RANDOM);
    return __real_esp_random();
}

void __wrap_esp_fill_random(void *buf, size_t len)
{
    // esp_tee_service_call(3, SS_ESP_FILL_RANDOM, (uint32_t)buf,
    //                      (uint32_t)len);
    __real_esp_fill_random(buf, len);
}

esp_err_t esp_tee_hmac_calculate(hmac_key_id_t key_id,
                                 esp_sha_type sha_type,
                                 const void *message,
                                 size_t message_len,
                                 uint8_t *hmac)
{
    return esp_tee_service_call(6, SS_ESP_TEE_HMAC_CALCULATE, (uint32_t)key_id, (uint32_t)sha_type,
                                (uint32_t)message, (uint32_t)message_len,
                                (uint32_t)hmac);
}

esp_err_t __wrap_esp_efuse_read_field_blob(const esp_efuse_desc_t *field[], void *dst, size_t dst_size_bits)
{
    return esp_tee_service_call(4, SS_ESP_EFUSE_READ_FIELD_BLOB, (uint32_t)field, (uint32_t)dst, (uint32_t)dst_size_bits);
}

bool __wrap_esp_efuse_check_secure_version(uint32_t secure_version)
{
    return esp_tee_service_call(4, SS_ESP_EFUSE_CHECK_SECURE_VERSION, secure_version);
}

uint32_t __wrap_efuse_hal_chip_revision(void)
{
    return esp_tee_service_call(1, SS_EFUSE_HAL_CHIP_REVISION);
}

bool __wrap_efuse_hal_get_disable_wafer_version_major(void)
{
    return esp_tee_service_call(1, SS_EFUSE_HAL_GET_DISABLE_WAFER_VERSION_MAJOR);
}

void __wrap_efuse_hal_get_mac(uint8_t *mac)
{
    esp_tee_service_call(2, SS_EFUSE_HAL_GET_MAC, mac);
}

uint32_t __wrap_efuse_hal_get_chip_ver_pkg(void)
{
    return esp_tee_service_call(1, SS_EFUSE_HAL_GET_CHIP_VER_PKG);
}

#if CONFIG_IDF_TARGET_ESP32S3

uint32_t __wrap_esp_rom_efuse_get_flash_wp_gpio(void)
{
    return esp_tee_service_call(1, SS_ESP_ROM_EFUSE_GET_FLASH_WP_GPIO);
}

uint32_t __wrap_esp_rom_efuse_get_opiconfig(void)
{
    return esp_tee_service_call(1, SS_ESP_ROM_EFUSE_GET_OPICONFIG);
}

uint32_t __wrap_efuse_hal_get_flash_type(void)
{
    return esp_tee_service_call(1, SS_EFUSE_HAL_GET_FLASH_TYPE);
}

#endif

uint32_t __wrap_esp_rom_efuse_get_flash_gpio_info(void)
{
    // TODO: IDF-7588
    // This is ideally the first secure service but we cannot enable bootloader flash yet
    // as the troubling API is called after this is called. For now, we can return 0 as its the default
    // return esp_tee_service_call(1, SS_ESP_ROM_EFUSE_GET_FLASH_GPIO_INFO);
    return 0;
}

bool __wrap_esp_flash_encryption_enabled(void)
{
    return esp_tee_service_call(1, SS_ESP_FLASH_ENCRYPTION_ENABLED);
}

#if CONFIG_IDF_TARGET_ESP32C6

void __wrap_esprv_intc_int_global_enable(void)
{
    esp_tee_service_call(1, SS_ESPRV_INTC_INT_GLOBAL_ENABLE);
}

void __wrap_esprv_intc_int_enable(uint32_t intr_mask)
{
    esp_tee_service_call(2, SS_ESPRV_INTC_INT_ENABLE, intr_mask);
}

void __wrap_esprv_intc_int_disable(uint32_t intr_mask)
{
    esp_tee_service_call(2, SS_ESPRV_INTC_INT_DISABLE, intr_mask);
}

void __wrap_esprv_intc_int_set_type(int intr_num, enum intr_type type)
{
    esp_tee_service_call(3, SS_ESPRV_INTC_INT_SET_TYPE, intr_num, type);
}

void __wrap_esprv_intc_int_set_priority(int rv_int_num, int priority)
{
    esp_tee_service_call(3, SS_ESPRV_INTC_INT_SET_PRIORITY, rv_int_num, priority);
}

void __wrap_esprv_intc_int_set_threshold(int priority_threshold)
{
    esp_tee_service_call(2, SS_ESPRV_INTC_INT_SET_THRESHOLD, priority_threshold);
}

void __wrap_esprv_intc_int_edge_ack(int intr_num)
{
    esp_tee_service_call(2, SS_ESPRV_INTC_INT_EDGE_ACK, intr_num);
}

/* MMU APIs */
IRAM_ATTR void __wrap_mmu_hal_map_region(uint32_t mmu_id, mmu_target_t mem_type, uint32_t vaddr, uint32_t paddr, uint32_t len, uint32_t *out_len)
{
    esp_tee_service_call(7, SS_MMU_HAL_MAP_REGION, mmu_id, mem_type, vaddr, paddr, len, out_len);
}

IRAM_ATTR void __wrap_mmu_hal_unmap_region(uint32_t mmu_id, uint32_t vaddr, uint32_t len)
{
    esp_tee_service_call(4, SS_MMU_HAL_UNMAP_REGION, mmu_id, vaddr, len);
}

IRAM_ATTR bool __wrap_mmu_hal_vaddr_to_paddr(uint32_t mmu_id, uint32_t vaddr, uint32_t *out_paddr, mmu_target_t *out_target)
{
    return esp_tee_service_call(5, SS_MMU_HAL_VADDR_TO_PADDR, mmu_id, vaddr, out_paddr, out_target);
}

IRAM_ATTR bool __wrap_mmu_hal_paddr_to_vaddr(uint32_t mmu_id, uint32_t paddr, mmu_target_t target, mmu_vaddr_t type, uint32_t *out_vaddr)
{
    return esp_tee_service_call(6, SS_MMU_HAL_PADDR_TO_VADDR, mmu_id, paddr, target, type, out_vaddr);
}

/* Flash APIs */
esp_err_t IRAM_ATTR __wrap_spi_flash_hal_device_config(spi_flash_host_inst_t *host)
{
    return esp_tee_service_call(2, SS_SPI_FLASH_HAL_DEVICE_CONFIG, host);
}

esp_err_t IRAM_ATTR __wrap_spi_flash_hal_read(spi_flash_host_inst_t *host, void *buffer, uint32_t address, uint32_t read_len)
{
    return esp_tee_service_call(5, SS_SPI_FLASH_HAL_READ, host, buffer, address, read_len);
}

void IRAM_ATTR __wrap_spi_flash_hal_program_page(spi_flash_host_inst_t *host, const void *buffer, uint32_t address, uint32_t length)
{
    esp_tee_service_call(5, SS_SPI_FLASH_HAL_PROGRAM_PAGE, host, buffer, address, length);
}

esp_err_t IRAM_ATTR __wrap_spi_flash_hal_common_command(spi_flash_host_inst_t *host, spi_flash_trans_t *trans)
{
    return esp_tee_service_call(3, SS_SPI_FLASH_HAL_COMMON_COMMAND, host, trans);
}

void IRAM_ATTR __wrap_spi_flash_hal_erase_sector(spi_flash_host_inst_t *host, uint32_t start_address)
{
    esp_tee_service_call(3, SS_SPI_FLASH_HAL_ERASE_SECTOR, host, start_address);
}

void IRAM_ATTR __wrap_spi_flash_hal_erase_block(spi_flash_host_inst_t *host, uint32_t start_address)
{
    esp_tee_service_call(3, SS_SPI_FLASH_HAL_ERASE_BLOCK, host, start_address);
}

esp_rom_spiflash_result_t IRAM_ATTR __wrap_esp_rom_spiflash_config_readmode(esp_rom_spiflash_read_mode_t mode)
{
    return esp_tee_service_call(2, SS_ESP_ROM_SPIFLASH_CONFIG_READMODE, mode);
}

esp_rom_spiflash_result_t IRAM_ATTR __wrap_esp_rom_spiflash_read(uint32_t src_addr, uint32_t *dest, int32_t len)
{
    return esp_tee_service_call(4, SS_ESP_ROM_SPIFLASH_READ, src_addr, dest, len);
}

esp_err_t IRAM_ATTR __wrap_spi_flash_hal_set_write_protect(spi_flash_host_inst_t *host, bool wp)
{
    return esp_tee_service_call(3, SS_SPI_FLASH_HAL_SET_WRITE_PROTECT, host, wp);
}

void IRAM_ATTR __wrap_spi_flash_hal_erase_chip(spi_flash_host_inst_t *host)
{
    esp_tee_service_call(2, SS_SPI_FLASH_HAL_ERASE_CHIP, host);
}

bool IRAM_ATTR __wrap_spi_flash_hal_supports_direct_write(spi_flash_host_inst_t *host, const void *p)
{
    return esp_tee_service_call(3, SS_SPI_FLASH_HAL_SUPPORTS_DIRECT_WRITE, host, p);
}

bool IRAM_ATTR __wrap_spi_flash_hal_supports_direct_read(spi_flash_host_inst_t *host, const void *p)
{
    return esp_tee_service_call(3, SS_SPI_FLASH_HAL_SUPPORTS_DIRECT_READ, host, p);
}

uint32_t IRAM_ATTR __wrap_spi_flash_hal_check_status(spi_flash_host_inst_t *host)
{
    return esp_tee_service_call(2, SS_SPI_FLASH_HAL_CHECK_STATUS, host);
}

esp_err_t IRAM_ATTR __wrap_spi_flash_chip_generic_config_host_io_mode(esp_flash_t *chip, uint32_t flags)
{
    return esp_tee_service_call(3, SS_SPI_FLASH_CHIP_GENERIC_CONFIG_HOST_IO_MODE, chip, flags);
}

esp_err_t IRAM_ATTR __wrap_memspi_host_flush_cache(spi_flash_host_inst_t *host, uint32_t addr, uint32_t size)
{
    return esp_tee_service_call(4, SS_MEMSPI_HOST_FLUSH_CACHE, host, addr, size);
}

void IRAM_ATTR __wrap_spi_flash_hal_resume(spi_flash_host_inst_t *host)
{
    esp_tee_service_call(2, SS_SPI_FLASH_HAL_RESUME, host);
}

void IRAM_ATTR __wrap_spi_flash_hal_suspend(spi_flash_host_inst_t *host)
{
    esp_tee_service_call(2, SS_SPI_FLASH_HAL_SUSPEND, host);
}

esp_err_t IRAM_ATTR __wrap_spi_flash_hal_setup_read_suspend(spi_flash_host_inst_t *host, const spi_flash_sus_cmd_conf *sus_conf)
{
    return esp_tee_service_call(6, SS_SPI_FLASH_HAL_SETUP_READ_SUSPEND, host, sus_conf);
}

IRAM_ATTR uint32_t __wrap_bootloader_flash_execute_command_common(
    uint8_t command,
    uint32_t addr_len, uint32_t address,
    uint8_t dummy_len,
    uint8_t mosi_len, uint32_t mosi_data,
    uint8_t miso_len)
{
    return esp_tee_service_call(8, SS_BOOTLOADER_FLASH_EXECUTE_COMMAND_COMMON,
                                command, addr_len, address, dummy_len, mosi_len,
                                mosi_data, miso_len);
}

void __wrap_wdt_hal_init(wdt_hal_context_t *hal, wdt_inst_t wdt_inst, uint32_t prescaler, bool enable_intr)
{
    esp_tee_service_call(5, SS_WDT_HAL_INIT, hal, wdt_inst, prescaler, enable_intr);
}

void __wrap_wdt_hal_deinit(wdt_hal_context_t *hal)
{
    esp_tee_service_call(2, SS_WDT_HAL_DEINIT, hal);
}

#endif //CONFIG_IDF_TARGET_ESP32C6
