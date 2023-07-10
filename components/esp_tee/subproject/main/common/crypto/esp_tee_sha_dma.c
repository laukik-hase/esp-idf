/*
 * SPDX-FileCopyrightText: 2022-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>
#include <sys/param.h>
#include "esp_tee.h"
#include "soc/lldesc.h"
#include "hal/gdma_ll.h"
#include "soc/periph_defs.h"
#include "soc/gdma_channel.h"
#include "soc/gdma_struct.h"
#include "soc/soc_caps.h"
#include "hal/clk_gate_ll.h"

#include "esp_attr.h"
#include "esp_memory_utils.h"
#include "esp_private/panic_reason.h"

#include "hal/clk_gate_ll.h"
#include "hal/gdma_ll.h"
#include "hal/sha_hal.h"

#include "esp_tee.h"
#include "heap/multi_heap.h"

static const char *TAG = "esp_tee_sha_dma";

/* ---------------------------------------------- GDMA-LL Implementations ------------------------------------------------- */

static int gdma_start(intptr_t input, intptr_t output)
{
    gdma_ll_rx_set_desc_addr(&GDMA, 0, output);
    gdma_ll_rx_start(&GDMA, 0);

    gdma_ll_tx_set_desc_addr(&GDMA, 0, input);
    gdma_ll_tx_start(&GDMA, 0);

    return 0;
}

/* Pair 0 should be reserved for secure world. */
void esp_sha_gdma_init(void)
{
    // enable APB to access GDMA registers
    periph_ll_enable_clk_clear_rst(PERIPH_GDMA_MODULE);

    // enable gdma clock
    gdma_ll_enable_clock(&GDMA, true);

    // reset channel
    gdma_ll_tx_reset_channel(&GDMA, 0);
    gdma_ll_rx_reset_channel(&GDMA, 0);

    gdma_ll_tx_enable_data_burst(&GDMA, 0, true);
    gdma_ll_tx_enable_descriptor_burst(&GDMA, 0, true);

    gdma_ll_rx_enable_data_burst(&GDMA, 0, false);
    gdma_ll_rx_enable_descriptor_burst(&GDMA, 0, false);

    gdma_ll_tx_connect_to_periph(&GDMA, 0, GDMA_TRIG_PERIPH_SHA, SOC_GDMA_TRIG_PERIPH_SHA0);
    gdma_ll_rx_connect_to_periph(&GDMA, 0, GDMA_TRIG_PERIPH_SHA, SOC_GDMA_TRIG_PERIPH_SHA0);
}

//TBD: argument no should be 1(input)
int esp_sha_dma_start(const lldesc_t *input, const lldesc_t *output)
{
    esp_sha_gdma_init();

    gdma_ll_tx_disconnect_from_periph(&GDMA, 0);
    gdma_ll_tx_connect_to_periph(&GDMA, 0, GDMA_TRIG_PERIPH_SHA, SOC_GDMA_TRIG_PERIPH_SHA0);

    /* Reset RX channel to ensure a known state */
    gdma_ll_rx_reset_channel(&GDMA, 0);

#if SOC_GDMA_SUPPORT_PSRAM
    gdma_ll_tx_set_block_size_psram(&GDMA, 0, GDMA_LL_EXT_MEM_BK_SIZE_16B);
    gdma_ll_rx_set_block_size_psram(&GDMA, 0, GDMA_LL_EXT_MEM_BK_SIZE_16B);
#endif //SOC_GDMA_SUPPORT_PSRAM

    gdma_start((intptr_t)input, (intptr_t)output);

    return 0;
}

/* ---------------------------------------------- DMA Implementations ------------------------------------------------- */

/* These are static due to:
 *  * Must be in DMA capable memory, so stack is not a safe place to put them
 *  * To avoid having to malloc/free them for every DMA operation
 */
static DRAM_ATTR lldesc_t s_dma_descr_input;
static DRAM_ATTR lldesc_t s_dma_descr_buf;

static bool s_check_dma_capable(const void *p)
{
    bool is_capable = false;
    /* TODO: Enable SPIRAM support with TEE
    #if CONFIG_SPIRAM
        is_capable |= esp_ptr_dma_ext_capable(p);
    #endif
    */
    is_capable |= esp_ptr_dma_capable(p);

    return is_capable;
}

/* Return block size (in bytes) for a given SHA type */
static inline size_t block_length(esp_sha_type type)
{
    switch (type) {
    case SHA1:
    case SHA2_224:
    case SHA2_256:
        return 64;
#if SOC_SHA_SUPPORT_SHA384
    case SHA2_384:
#endif
#if SOC_SHA_SUPPORT_SHA512
    case SHA2_512:
#endif
#if SOC_SHA_SUPPORT_SHA512_T
    case SHA2_512224:
    case SHA2_512256:
    case SHA2_512T:
#endif
        return 128;
    default:
        return 0;
    }
}

/* Hash the input block by block, using non-DMA mode */
static void esp_sha_block_mode(esp_sha_type sha_type, const uint8_t *input, uint32_t ilen,
                               const uint8_t *buf, uint32_t buf_len, bool is_first_block)
{
    size_t blk_len = 0;
    size_t blk_word_len = 0;
    int num_block = 0;

    blk_len = block_length(sha_type);
    blk_word_len =  blk_len / 4;
    num_block = ilen / blk_len;

    if (buf_len != 0) {
        sha_hal_hash_block(sha_type, buf, blk_word_len, is_first_block);
        is_first_block = false;
    }

    for (int i = 0; i < num_block; i++) {
        sha_hal_hash_block(sha_type, input + blk_len * i, blk_word_len, is_first_block);
        is_first_block = false;
    }
}

static int esp_sha_dma_process(esp_sha_type sha_type, const void *input, uint32_t ilen,
                               const void *buf, uint32_t buf_len, bool is_first_block)
{
    int ret = 0;
    lldesc_t *dma_descr_head;
    size_t num_blks = (ilen + buf_len) / block_length(sha_type);

    memset(&s_dma_descr_input, 0, sizeof(lldesc_t));
    memset(&s_dma_descr_buf, 0, sizeof(lldesc_t));

    /* DMA descriptor for Memory to DMA-SHA transfer */
    if (ilen) {
        s_dma_descr_input.length = ilen;
        s_dma_descr_input.size = ilen;
        s_dma_descr_input.owner = 1;
        s_dma_descr_input.eof = 1;
        s_dma_descr_input.buf = (uint8_t *)input;
        dma_descr_head = &s_dma_descr_input;
    }
    /* Check after input to overide head if there is any buf*/
    if (buf_len) {
        s_dma_descr_buf.length = buf_len;
        s_dma_descr_buf.size = buf_len;
        s_dma_descr_buf.owner = 1;
        s_dma_descr_buf.eof = 1;
        s_dma_descr_buf.buf = (uint8_t *)buf;
        dma_descr_head = &s_dma_descr_buf;
    }

    /* Link DMA lists */
    if (buf_len && ilen) {
        s_dma_descr_buf.eof = 0;
        s_dma_descr_buf.empty = (uint32_t)(&s_dma_descr_input);
    }

    if (esp_sha_dma_start(dma_descr_head, NULL) != 0) { //TBD: ESP_OK) {
        ESP_LOGE(TAG, "esp_sha_dma_start() failed - no DMA channel available");
        return -1;
    }

    sha_hal_hash_dma(sha_type, num_blks, is_first_block);

    sha_hal_wait_idle();

    return ret;
}


/* Performs SHA on multiple blocks at a time using DMA
   splits up into smaller operations for inputs that exceed a single DMA list
 */
int esp_sha_dma(esp_sha_type sha_type, const void *input, uint32_t ilen,
                const void *buf, uint32_t buf_len, bool is_first_block)
{
    int ret = 0;
    unsigned char *dma_cap_buf = NULL;
    int dma_op_num = ( ilen / (SOC_SHA_DMA_MAX_BUFFER_SIZE + 1) ) + 1;

    if (buf_len > block_length(sha_type)) {
        ESP_LOGE(TAG, "SHA DMA buf_len cannot exceed max size for a single block");
        return -1;
    }

    /* DMA cannot access memory in flash, hash block by block instead of using DMA */
    if (!esp_ptr_dma_ext_capable(input) && !esp_ptr_dma_capable(input) && (ilen != 0)) {
        esp_sha_block_mode(sha_type, input, ilen, buf, buf_len, is_first_block);
        return 0;
    }

    /* TODO: Enable SPIRAM support with TEE
    #if CONFIG_SPIRAM && SOC_PSRAM_DMA_CAPABLE
        if (esp_ptr_external_ram(input)) {
            Cache_WriteBack_Addr((uint32_t)input, ilen);
        }
        if (esp_ptr_external_ram(buf)) {
            Cache_WriteBack_Addr((uint32_t)buf, buf_len);
        }
    #endif
    */
    /* Copy to internal buf if buf is in non DMA capable memory */
    if (!s_check_dma_capable(buf)  && (buf_len != 0)) {
        dma_cap_buf = tee_heap_malloc(sizeof(unsigned char) * buf_len);
        if (dma_cap_buf == NULL) {
            tee_printf("Failed to allocate memory\n");
            ret = -1;
            goto cleanup;
        }
        memset(dma_cap_buf, 0x00, buf_len);
        memcpy(dma_cap_buf, buf, buf_len);
        buf = dma_cap_buf;
    }

    /* The max amount of blocks in a single hardware operation is 2^6 - 1 = 63
       Thus we only do a single DMA input list + dma buf list,
       which is max 3968/64 + 64/64 = 63 blocks */
    for (int i = 0; i < dma_op_num; i++) {

        int dma_chunk_len = MIN(ilen, SOC_SHA_DMA_MAX_BUFFER_SIZE);

        ret = esp_sha_dma_process(sha_type, input, dma_chunk_len, buf, buf_len, is_first_block);

        if (ret != 0) {
            goto cleanup;
        }

        ilen -= dma_chunk_len;
        input = (uint8_t *)input + dma_chunk_len;

        // Only append buf to the first operation
        buf_len = 0;
        is_first_block = false;
    }

cleanup:
    return ret;
}
