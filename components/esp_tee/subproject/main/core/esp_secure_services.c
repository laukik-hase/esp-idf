/*
 * SPDX-FileCopyrightText: 2021-2025 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <stdarg.h>
#include "esp_cpu.h"
#include "esp_efuse.h"
#include "hal/efuse_hal.h"

#include "esp_rom_efuse.h"
#include "esp_rom_spiflash.h"
#include "esp_flash_encrypt.h"
#include "hal/sha_hal.h"
#include "soc/soc_caps.h"
#include "esp_fault.h"

#include "esp_tee.h"
#include "secure_service_num.h"

#include "esp_tee_aes.h"
#include "esp_tee_sha.h"
#include "esp_tee_random.h"
#include "esp_tee_flash.h"
#include "esp_tee_sec_storage.h"
#include "esp_tee_ota_ops.h"
#include "esp_attestation.h"

#if CONFIG_IDF_TARGET_ARCH_XTENSA
#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/world_controller_reg.h"
#include "esp_tee_pms_int.h"
#include "permc_ll.h"
#endif
#include "xtensa/hal.h"
#include "xtensa/corebits.h"
#include "xtensa/xtruntime.h"
#endif

#if CONFIG_IDF_TARGET_ESP32C6
#include "hal/mmu_hal.h"
#include "hal/wdt_hal.h"
#include "hal/spi_flash_hal.h"
#include "esp_flash.h"
#include "spi_flash_chip_generic.h"
#include "memspi_host_driver.h"
#include "bootloader_utility_tee.h"
#endif

#define ESP_TEE_MAX_INPUT_ARG 10

static const char *TAG = "esp_tee_sec_srv";

#if CONFIG_IDF_TARGET_ESP32S3
extern uint32_t w1_rtn;

static bool _pms_isr_init[CONFIG_SOC_CPU_CORES_NUM];
#endif

typedef void (*secure_service_t)(void);

extern const secure_service_t tee_secure_service_table[];

#if CONFIG_IDF_TARGET_ESP32C6

/* TODO: IDF-10434 refactor to move secure services in separate file. */
extern void esp_tee_intc_int_global_enable(void);
extern void esp_tee_intc_int_enable(uint32_t intr_mask);
extern void esp_tee_intc_int_disable(uint32_t intr_mask);
extern void esp_tee_intc_int_set_priority(int rv_int_num, int priority);
extern void esp_tee_intc_int_set_type(int intr_num, enum intr_type type);
extern void esp_tee_intc_int_set_threshold(int priority_threshold);
extern void esp_tee_intc_int_edge_ack(int intr_num);
#endif
bool is_valid_ree_address(const void *ree_addr)
{
    return ((((size_t)ree_addr >= SOC_NS_IDRAM_START) &&
             ((size_t)ree_addr < SOC_NS_IDRAM_END)
            ) ||
#if CONFIG_IDF_TARGET_ESP32S3
            (((size_t)ree_addr >= SOC_NS_DRAM_START) &&
             ((size_t)ree_addr < SOC_NS_DRAM_END)
            ) ||
            (((size_t)ree_addr >= SOC_RTC_DRAM_LOW) &&
             ((size_t)ree_addr < SOC_RTC_DRAM_HIGH)
            ) ||
#endif
            ((ree_addr >= esp_tee_app_config.ns_drom_start) &&
             ((size_t)ree_addr < ESP_TEE_MMU_MMAP_RESV_START_VADDR)
            ) ||
            (((size_t)ree_addr >= SOC_RTC_DATA_LOW) &&
             ((size_t)ree_addr < SOC_RTC_DATA_HIGH)
            )
           );
}

void _ss_invalid_secure_service(void)
{
    assert(0);
}

int _ss_esp_aes_crypt_cbc(esp_aes_context *ctx,
                          int mode,
                          size_t length,
                          unsigned char iv[16],
                          const unsigned char *input,
                          unsigned char *output )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + length)) && is_valid_ree_address((void *)(output + length))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_cbc(ctx, mode, length, iv, input, output);
}

int _ss_esp_aes_crypt_ctr(esp_aes_context *ctx,
                          size_t length,
                          size_t *nc_off,
                          unsigned char nonce_counter[16],
                          unsigned char stream_block[16],
                          const unsigned char *input,
                          unsigned char *output )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + length)) && is_valid_ree_address((void *)(output + length))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_ctr(ctx, length, nc_off, nonce_counter, stream_block, input, output);
}

int _ss_esp_aes_crypt_cfb8(esp_aes_context *ctx,
                           int mode,
                           size_t length,
                           unsigned char iv[16],
                           const unsigned char *input,
                           unsigned char *output )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + length)) && is_valid_ree_address((void *)(output + length))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_cfb8(ctx, mode, length, iv, input, output);
}

int _ss_esp_aes_crypt_cfb128(esp_aes_context *ctx,
                             int mode,
                             size_t length,
                             size_t *iv_off,
                             unsigned char iv[16],
                             const unsigned char *input,
                             unsigned char *output )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + length)) && is_valid_ree_address((void *)(output + length))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_cfb128(ctx, mode, length, iv_off, iv, input, output);
}

int _ss_esp_aes_crypt_ofb(esp_aes_context *ctx,
                          size_t length,
                          size_t *iv_off,
                          unsigned char iv[16],
                          const unsigned char *input,
                          unsigned char *output )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + length)) && is_valid_ree_address((void *)(output + length))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_ofb(ctx, length, iv_off, iv, input, output);
}

int _ss_esp_aes_crypt_ecb(esp_aes_context *ctx,
                          int mode,
                          const unsigned char input[16],
                          unsigned char output[16] )
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + 16)) && is_valid_ree_address((void *)(output + 16))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_aes_crypt_ecb(ctx, mode, input, output);
}

void _ss_esp_rom_route_intr_matrix(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    return tee_intr_matrix_set(cpu_no, model_num, intr_num);
}

void _ss_esp_sha_write_digest_state(esp_sha_type sha_type, void *digest_state)
{
    sha_hal_write_digest(sha_type, digest_state);
}

int _ss_esp_sha_dma(esp_sha_type sha_type, const void *input, uint32_t ilen,
                    const void *buf, uint32_t buf_len, bool is_first_block)
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)buf)) &
                       (is_valid_ree_address((void *)((char *)input + ilen)) &&
                        is_valid_ree_address((void *)((char *)buf + buf_len)))
                      );

    if (!valid_addr) {
        return -1;
    }
    ESP_FAULT_ASSERT(valid_addr);

    return esp_sha_dma(sha_type, input, ilen, buf, buf_len, is_first_block);
}

void _ss_esp_sha_read_digest_state(esp_sha_type sha_type, void *digest_state)
{
    sha_hal_read_digest(sha_type, digest_state);
}

void _ss_esp_sha(esp_sha_type sha_type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    bool valid_addr = ((is_valid_ree_address((void *)input) && is_valid_ree_address((void *)output)) &
                       (is_valid_ree_address((void *)(input + ilen))));

    if (!valid_addr) {
        return;
    }

    ESP_FAULT_ASSERT(valid_addr);

    esp_sha(sha_type, input, ilen, output);
}

#if SOC_SHA_SUPPORT_SHA512
int _ss_esp_sha_512_t_init_hash(uint16_t t)
{
    return esp_sha_512_t_init_hash(t);
}
#endif

uint32_t _ss_esp_random(void)
{
    return esp_random();
}

void _ss_esp_fill_random(void *buf, size_t len)
{
    bool valid_addr = ((is_valid_ree_address((void *)buf)) &
                       (is_valid_ree_address((void *)((char *)buf + len))));

    if (!valid_addr) {
        return;
    }

    ESP_FAULT_ASSERT(valid_addr);

    esp_fill_random(buf, len);
}

void _ss_tee_intr_matrix_set(int cpu_no, uint32_t model_num, uint32_t intr_num)
{
    tee_intr_matrix_set(cpu_no, model_num, intr_num);
}

esp_err_t _ss_esp_efuse_read_field_blob(const esp_efuse_desc_t *field[], void *dst, size_t dst_size_bits)
{
    if ((field != NULL) && (field[0]->efuse_block >= EFUSE_BLK4)) {
        return ESP_ERR_INVALID_ARG;
    }

    return esp_efuse_read_field_blob(field, dst, dst_size_bits);
}

bool _ss_esp_efuse_check_secure_version(uint32_t secure_version)
{
    return esp_efuse_check_secure_version(secure_version);
}

uint32_t _ss_efuse_hal_chip_revision(void)
{
    return efuse_hal_chip_revision();
}

bool _ss_efuse_hal_get_disable_wafer_version_major(void)
{
    return efuse_hal_get_disable_wafer_version_major();
}

void _ss_efuse_hal_get_mac(uint8_t *mac)
{
    bool valid_addr = ((is_valid_ree_address((void *)mac)) &
                       (is_valid_ree_address((void *)(mac + 6))));

    if (!valid_addr) {
        return;
    }

    ESP_FAULT_ASSERT(valid_addr);

    efuse_hal_get_mac(mac);
}

uint32_t _ss_efuse_hal_get_chip_ver_pkg(void)
{
    return efuse_hal_get_chip_ver_pkg();
}

uint32_t _ss_esp_rom_efuse_get_flash_gpio_info(void)
{
    return esp_rom_efuse_get_flash_gpio_info();
}

#if CONFIG_IDF_TARGET_ESP32S3

uint32_t _ss_esp_rom_efuse_get_flash_wp_gpio(void)
{
    return esp_rom_efuse_get_flash_wp_gpio();
}

uint32_t _ss_esp_rom_efuse_get_opiconfig(void)
{
    return esp_rom_efuse_get_opiconfig();
}

uint32_t _ss_efuse_hal_get_flash_type(void)
{
    return efuse_ll_get_flash_type();
}

#endif

bool _ss_esp_flash_encryption_enabled(void)
{
    uint32_t flash_crypt_cnt = 0;
#ifndef CONFIG_EFUSE_VIRTUAL_KEEP_IN_FLASH
    flash_crypt_cnt = efuse_ll_get_flash_crypt_cnt();
#else
    esp_efuse_read_field_blob(ESP_EFUSE_SPI_BOOT_CRYPT_CNT, &flash_crypt_cnt, ESP_EFUSE_SPI_BOOT_CRYPT_CNT[0]->bit_count)    ;
#endif
    /* __builtin_parity is in flash, so we calculate parity inline */
    bool enabled = false;
    while (flash_crypt_cnt) {
        if (flash_crypt_cnt & 1) {
            enabled = !enabled;
        }
        flash_crypt_cnt >>= 1;
    }
    return enabled;
}

esp_err_t _ss_esp_tee_sec_storage_init(void)
{
    return esp_tee_sec_storage_init();
}

esp_err_t _ss_esp_tee_sec_storage_gen_key(uint16_t slot_id, uint8_t key_type)
{
    return esp_tee_sec_storage_gen_key(slot_id, key_type);
}

esp_err_t _ss_esp_tee_sec_storage_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, esp_tee_sec_storage_sign_t *out_sign)
{
    bool valid_addr = ((is_valid_ree_address((void *)hash) && is_valid_ree_address((void *)out_sign)) &
                       (is_valid_ree_address((void *)(hash + hlen)) &&
                        is_valid_ree_address((void *)((char *)out_sign + sizeof(esp_tee_sec_storage_sign_t)))));

    if (!valid_addr) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_tee_sec_storage_get_signature(slot_id, hash, hlen, out_sign);
}

esp_err_t _ss_esp_tee_sec_storage_get_pubkey(uint16_t slot_id, esp_tee_sec_storage_pubkey_t *pubkey)
{
    bool valid_addr = ((is_valid_ree_address((void *)pubkey)) &
                       (is_valid_ree_address((void *)((char *)pubkey + sizeof(esp_tee_sec_storage_pubkey_t)))));

    if (!valid_addr) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_tee_sec_storage_get_pubkey(slot_id, pubkey);
}

bool _ss_esp_tee_sec_storage_is_slot_empty(uint16_t slot_id)
{
    return esp_tee_sec_storage_is_slot_empty(slot_id);
}

esp_err_t _ss_esp_tee_sec_storage_clear_slot(uint16_t slot_id)
{
    return esp_tee_sec_storage_clear_slot(slot_id);
}

esp_err_t _ss_esp_tee_sec_storage_encrypt(uint16_t slot_id, uint8_t *input, uint8_t len, uint8_t *aad,
        uint16_t aad_len, uint8_t *tag, uint16_t tag_len, uint8_t *output)
{
    bool valid_addr = (is_valid_ree_address((void *)input) && is_valid_ree_address((void *)tag) &&
                       is_valid_ree_address((void *)output));

    valid_addr &= (is_valid_ree_address((void *)(input + len)) && is_valid_ree_address((void *)(tag + tag_len)) &&
                   is_valid_ree_address((void *)(output + len))
                  );

    if (aad) {
        valid_addr &= (is_valid_ree_address((void *)aad) && is_valid_ree_address((void *)(aad + aad_len)));
    }

    if (!valid_addr) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_tee_sec_storage_encrypt(slot_id, input, len, aad, aad_len, tag, tag_len, output);
}

esp_err_t _ss_esp_tee_sec_storage_decrypt(uint16_t slot_id, uint8_t *input, uint8_t len, uint8_t *aad,
        uint16_t aad_len, uint8_t *tag, uint16_t tag_len, uint8_t *output)
{
    bool valid_addr = (is_valid_ree_address((void *)input) && is_valid_ree_address((void *)tag) &&
                       is_valid_ree_address((void *)output));

    valid_addr &= (is_valid_ree_address((void *)(input + len)) && is_valid_ree_address((void *)(tag + tag_len)) &&
                   is_valid_ree_address((void *)(output + len))
                  );

    if (aad) {
        valid_addr &= (is_valid_ree_address((void *)aad) && is_valid_ree_address((void *)(aad + aad_len)));
    }

    if (!valid_addr) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_tee_sec_storage_decrypt(slot_id, input, len, aad, aad_len, tag, tag_len, output);
}

int _ss_esp_tee_ota_begin(void)
{
    return esp_tee_ota_begin();
}

int _ss_esp_tee_ota_write(uint32_t rel_offset, void *data, size_t size)
{
    bool valid_addr = ((is_valid_ree_address((void *)data)) &
                       (is_valid_ree_address((void *)((char *)data + size))));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_tee_ota_write(rel_offset, data, size);
}

int _ss_esp_tee_ota_end(void)
{
    return esp_tee_ota_end();
}

esp_err_t _ss_esp_tee_att_generate_token(const uint32_t nonce, const uint32_t client_id, const char *psa_cert_ref,
        uint8_t *token_buf, const size_t token_buf_size, uint32_t *token_len)
{
    bool valid_addr = (is_valid_ree_address((void *)psa_cert_ref) && is_valid_ree_address((void *)token_buf) &&
                       is_valid_ree_address((void *)token_len));

    valid_addr &= (is_valid_ree_address((void *)((char *)psa_cert_ref + 32)) && is_valid_ree_address((void *)((char *)token_buf + token_buf_size)));

    if (!valid_addr) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_att_generate_token(nonce, client_id, psa_cert_ref, token_buf, token_buf_size, token_len);
}

#if CONFIG_IDF_TARGET_ESP32C6

void _ss_esprv_intc_int_global_enable(void)
{
    esp_tee_intc_int_global_enable();
}

void _ss_esprv_intc_int_enable(uint32_t intr_mask)
{
    esp_tee_intc_int_enable(intr_mask);
}

void _ss_esprv_intc_int_disable(uint32_t intr_mask)
{
    esp_tee_intc_int_disable(intr_mask);
}

void _ss_esprv_intc_int_set_type(int intr_num, enum intr_type type)
{
    esp_tee_intc_int_set_type(intr_num, type);
}

void _ss_esprv_intc_int_set_priority(int rv_int_num, int priority)
{
    esp_tee_intc_int_set_priority(rv_int_num, priority);
}

void _ss_esprv_intc_int_set_threshold(int priority_threshold)
{
    esp_tee_intc_int_set_threshold(priority_threshold);
}

void _ss_esprv_intc_int_edge_ack(int intr_num)
{
    esp_tee_intc_int_edge_ack(intr_num);
}

/* MMU APIs */
void _ss_mmu_hal_map_region(uint32_t mmu_id, mmu_target_t mem_type, uint32_t vaddr,
                            uint32_t paddr, uint32_t len, uint32_t *out_len)
{
    bool tee_addr = (tee_addr_in_protected_vrange(vaddr) || tee_addr_in_protected_prange(paddr));

    if (tee_addr) {
        abort();
    }

    ESP_FAULT_ASSERT(!tee_addr);

    mmu_hal_map_region(mmu_id, mem_type, vaddr, paddr, len, out_len);
}

void _ss_mmu_hal_unmap_region(uint32_t mmu_id, uint32_t vaddr, uint32_t len)
{
    bool tee_addr = tee_addr_in_protected_vrange(vaddr);

    if (tee_addr) {
        abort();
    }

    ESP_FAULT_ASSERT(!tee_addr);

    mmu_hal_unmap_region(mmu_id, vaddr, len);
}

bool _ss_mmu_hal_vaddr_to_paddr(uint32_t mmu_id, uint32_t vaddr, uint32_t *out_paddr, mmu_target_t *out_target)
{
    bool valid_addr = is_valid_ree_address((void *)out_paddr);

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return mmu_hal_vaddr_to_paddr(mmu_id, vaddr, out_paddr, out_target);
}

bool _ss_mmu_hal_paddr_to_vaddr(uint32_t mmu_id, uint32_t paddr, mmu_target_t target, mmu_vaddr_t type, uint32_t *out_vaddr)
{
    bool valid_addr = is_valid_ree_address((void *)out_vaddr);

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return mmu_hal_paddr_to_vaddr(mmu_id, paddr, target, type, out_vaddr);
}

/* Flash APIs */
esp_err_t _ss_spi_flash_hal_device_config(spi_flash_host_inst_t *host)
{
    return spi_flash_hal_device_config(host);
}

esp_err_t _ss_spi_flash_hal_read(spi_flash_host_inst_t *host, void *buffer, uint32_t address, uint32_t read_len)
{
    bool valid_addr = (!(tee_addr_in_protected_prange(address)) && is_valid_ree_address((void *)buffer)) &
                      (is_valid_ree_address((void *)((char *)buffer + read_len)));

    if (!valid_addr) {
        return ESP_FAIL;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return spi_flash_hal_read(host, buffer, address, read_len);
}

void _ss_spi_flash_hal_program_page(spi_flash_host_inst_t *host, const void *buffer, uint32_t address, uint32_t length)
{
    bool valid_addr = (!(tee_addr_in_protected_prange(address)) && is_valid_ree_address((void *)buffer)) &
                      (is_valid_ree_address((void *)((char *)buffer + length)));

    if (!valid_addr) {
        abort();
    }

    ESP_FAULT_ASSERT(valid_addr);

    spi_flash_hal_program_page(host, buffer, address, length);
}

esp_err_t _ss_spi_flash_hal_common_command(spi_flash_host_inst_t *host, spi_flash_trans_t *trans)
{
    return spi_flash_hal_common_command(host, trans);
}

void _ss_spi_flash_hal_erase_sector(spi_flash_host_inst_t *host, uint32_t start_address)
{
    bool tee_addr = tee_addr_in_protected_prange(start_address);

    if (tee_addr) {
        abort();
    }

    ESP_FAULT_ASSERT(!tee_addr);

    spi_flash_hal_erase_sector(host, start_address);
}

void _ss_spi_flash_hal_erase_block(spi_flash_host_inst_t *host, uint32_t start_address)
{
    bool tee_addr = tee_addr_in_protected_prange(start_address);

    if (tee_addr) {
        abort();
    }

    ESP_FAULT_ASSERT(!tee_addr);

    spi_flash_hal_erase_block(host, start_address);
}

esp_err_t _ss_spi_flash_hal_set_write_protect(spi_flash_host_inst_t *host, bool wp)
{
    return spi_flash_hal_set_write_protect(host, wp);
}

void _ss_spi_flash_hal_erase_chip(spi_flash_host_inst_t *host)
{
    spi_flash_hal_erase_chip(host);
}

bool _ss_spi_flash_hal_supports_direct_write(spi_flash_host_inst_t *host, const void *p)
{
    return spi_flash_hal_supports_direct_write(host, p);
}

bool _ss_spi_flash_hal_supports_direct_read(spi_flash_host_inst_t *host, const void *p)
{
    return spi_flash_hal_supports_direct_read(host, p);
}

uint32_t _ss_spi_flash_hal_check_status(spi_flash_host_inst_t *host)
{
    return spi_flash_hal_check_status(host);
}

esp_err_t _ss_spi_flash_chip_generic_config_host_io_mode(esp_flash_t *chip, uint32_t flags)
{
    return spi_flash_chip_generic_config_host_io_mode(chip, flags);
}

esp_err_t _ss_memspi_host_flush_cache(spi_flash_host_inst_t *host, uint32_t addr, uint32_t size)
{
    return memspi_host_flush_cache(host, addr, size);
}

void _ss_spi_flash_hal_resume(spi_flash_host_inst_t *host)
{
    spi_flash_hal_resume(host);
}

void _ss_spi_flash_hal_suspend(spi_flash_host_inst_t *host)
{
    spi_flash_hal_suspend(host);
}

esp_err_t _ss_spi_flash_hal_setup_read_suspend(spi_flash_host_inst_t *host, const spi_flash_sus_cmd_conf *sus_conf)
{
    return spi_flash_hal_setup_read_suspend(host, sus_conf);
}

esp_rom_spiflash_result_t _ss_esp_rom_spiflash_config_readmode(esp_rom_spiflash_read_mode_t mode)
{
    return esp_rom_spiflash_config_readmode(mode);
}

esp_rom_spiflash_result_t _ss_esp_rom_spiflash_read(uint32_t src_addr, uint32_t *dest, int32_t len)
{
    bool valid_addr = (is_valid_ree_address((void *)dest) && is_valid_ree_address((void *)((char *)dest + len)));

    if (!valid_addr) {
        return -1;
    }

    ESP_FAULT_ASSERT(valid_addr);

    return esp_rom_spiflash_read(src_addr, dest, len);
}

IRAM_ATTR uint32_t _ss_bootloader_flash_execute_command_common(
    uint8_t command,
    uint32_t addr_len, uint32_t address,
    uint8_t dummy_len,
    uint8_t mosi_len, uint32_t mosi_data,
    uint8_t miso_len)
{
    return bootloader_flash_execute_command_common(command, addr_len, address, dummy_len,
            mosi_len, mosi_data, miso_len);
}

void _ss_wdt_hal_init(wdt_hal_context_t *hal, wdt_inst_t wdt_inst, uint32_t prescaler, bool enable_intr)
{
    wdt_hal_init(hal, wdt_inst, prescaler, enable_intr);
}

void _ss_wdt_hal_deinit(wdt_hal_context_t *hal)
{
    wdt_hal_deinit(hal);
}
#endif

/**
 * @brief Entry point to the TEE binary during secure service call. It decipher the call and dispatch it
 *        to corresponding Secure Service API in secure world.
 */
int esp_tee_service_dispatcher(int argc, va_list ap)
{
    uint32_t sid, argv[10], *argp;
    void *fp_secure_service;
    int ret = -1;

#if CONFIG_IDF_TARGET_ESP32S3
    /* Permission violation interrupts are enabled from here so that it can be enabled on their respective cores */
    int core = esp_cpu_get_core_id();
    if (!_pms_isr_init[core]) {
        esp_tee_pms_sram_int_enable(core);
        esp_tee_pms_pif_int_enable(core);
        esp_tee_pms_flash_int_enable(core);
        _pms_isr_init[core] = 1;

        permc_ll_flash_spi1_set_perm(PERMC_AREA_0, PERMC_ACCESS_NONE);
    }
#endif

    if (argc > ESP_TEE_MAX_INPUT_ARG) {
        ESP_LOGE(TAG, "Input arguments overflow! Recieved %d, Permitted %d",
                 argc, ESP_TEE_MAX_INPUT_ARG);
        ret = -1;
        goto return_to_ns;
    }

    sid = va_arg(ap, uint32_t);
    argc--;

    if (sid >= MAX_SECURE_SERVICES) {
        ESP_LOGE(TAG, "Invalid Service ID!");
        ret = -1;
        va_end(ap);
        goto return_to_ns;
    }

    fp_secure_service = (void *)tee_secure_service_table[sid];

    for (int i = 0; (i < argc); i++) {
        argv[i] = va_arg(ap, uint32_t);
    }
    argp = &argv[0];

#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
    asm volatile(
        "mov a2, %3 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a10, %2, 0 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a11, %2, 4 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a12, %2, 8 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a13, %2, 12 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a14, %2, 16 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "l32i a15, %2, 20 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "beqz a2, service_call \n\t" \

        "addi %2, %2, 24 \n\t" \
        "mov a3, a1 \n\t" \
        "loop: \n\t" \
        "l32i a4, %2, 0 \n\t" \
        "s32i a4, a3, 0 \n\t" \
        "addi a2, a2, -1 \n\t" \
        "addi a3, a3, 4 \n\t" \
        "addi %2, %2, 4 \n\t" \
        "bnez a2, loop \n\t" \

        "service_call: \n\t" \
        "callx8 %4 \n\t" \
        "mov %0, a10 \n\t" \
        : "=r"(ret), "=r"(argp)
        : "r"(argp), "r"(argc), "r"(fp_secure_service)
        /* TODO: IDF-7351 - There should be no need to add stack pointer
         * (a1) to the clobbered regiusters list. To be verified going ahead.
         */
        : "a1", "a2", "a3", "a4", "a10", "a11", "a12", "a13", "a14", "a15"

    );
#else
    asm volatile(
        "addi t0, %1, 0 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a0, 0(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a1, 4(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a2, 8(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a3, 12(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a4, 16(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a5, 20(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a6, 24(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "lw a7, 28(%3) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "beqz t0, service_call \n\t" \

        "addi %3, %3, 32 \n\t" \
        "mv t2, sp \n\t" \
        "loop: \n\t" \
        "lw t1, 0(%3) \n\t" \
        "sw t1, 0(t2) \n\t" \
        "addi t0, t0, -1 \n\t" \
        "addi t2, t2, 4 \n\t" \
        "addi %3, %3, 4 \n\t" \
        "bnez t0, loop \n\t" \

        "service_call: \n\t" \
        "mv t1, %2 \n\t" \
        "jalr 0(t1) \n\t" \
        "addi %0, a0, 0 \n\t" \
        : "=r"(ret)
        : "r"(argc), "r"(fp_secure_service), "r"(argp)
        : "a0", "a1", "a2", "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t4"
    );

#endif

return_to_ns:


#ifdef CONFIG_IDF_TARGET_ARCH_XTENSA
    /* Spill live register frame into stack before leaving the secure world.
     * This is to prevent from leaking any data from secure world to
     * non-secure world through live frame in physical register file.
     */
    xthal_window_spill();


    /* Keep all the interrupt silent during context switch process. */
    uint32_t r1, r2;
    r1 = r2 = 0;
    asm volatile(
        "rsr %1, PS \n\t" \
        "movi %2, "XTSTR(PS_INTLEVEL_MASK)" \n\t" \
        "or  %1, %1, %2 \n\t" \
        "wsr %1, PS \n\t" \
        : "=r"(r1), "=r"(r2)
        : "r"(r1), "r"(r2)
    );

    /* Configure world controller to return to World1 */
    esp_tee_world_ctrl_config(w1_rtn);
#endif

    return ret;
}
