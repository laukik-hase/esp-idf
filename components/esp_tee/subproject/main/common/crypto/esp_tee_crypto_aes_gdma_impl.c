/*
 * SPDX-FileCopyrightText: 2020-2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "soc/lldesc.h"
#include "soc/soc_caps.h"
#include "hal/gdma_ll.h"
#include "soc/periph_defs.h"
#include "soc/gdma_channel.h"
#include "soc/gdma_struct.h"
#include "hal/clk_gate_ll.h"

#define DMA_SEC_CHANNEL 0

static int gdma_start(intptr_t input, intptr_t output)
{
    gdma_ll_rx_set_desc_addr(&GDMA, DMA_SEC_CHANNEL, output);
    gdma_ll_rx_start(&GDMA, DMA_SEC_CHANNEL);

    gdma_ll_tx_set_desc_addr(&GDMA, DMA_SEC_CHANNEL, input);
    gdma_ll_tx_start(&GDMA, DMA_SEC_CHANNEL);

    return 0;
}

/* Pair 0 should be reserved for secure world. */
void esp_aes_gdma_init(void)
{
    // enable APB to access GDMA registers
    periph_ll_enable_clk_clear_rst(PERIPH_GDMA_MODULE);

    // enable gdma clock
    gdma_ll_enable_clock(&GDMA, true);

    // reset channel
    gdma_ll_tx_reset_channel(&GDMA, DMA_SEC_CHANNEL);
    gdma_ll_rx_reset_channel(&GDMA, DMA_SEC_CHANNEL);

    gdma_ll_tx_enable_data_burst(&GDMA, DMA_SEC_CHANNEL, true);
    gdma_ll_tx_enable_descriptor_burst(&GDMA, DMA_SEC_CHANNEL, true);

    gdma_ll_rx_enable_data_burst(&GDMA, DMA_SEC_CHANNEL, false);
    gdma_ll_rx_enable_descriptor_burst(&GDMA, DMA_SEC_CHANNEL, false);

#if SOC_GDMA_SUPPORT_PSRAM
    int tx_ch_id = 0, rx_ch_id = 0;
    gdma_ll_tx_set_block_size_psram(&GDMA, tx_ch_id, GDMA_LL_EXT_MEM_BK_SIZE_16B);
    gdma_ll_rx_set_block_size_psram(&GDMA, rx_ch_id, GDMA_LL_EXT_MEM_BK_SIZE_16B);
#endif // SOC_GDMA_SUPPORT_PSRAM

    gdma_ll_tx_connect_to_periph(&GDMA, DMA_SEC_CHANNEL, GDMA_TRIG_PERIPH_AES, SOC_GDMA_TRIG_PERIPH_AES0);
    gdma_ll_rx_connect_to_periph(&GDMA, DMA_SEC_CHANNEL, GDMA_TRIG_PERIPH_AES, SOC_GDMA_TRIG_PERIPH_AES0);
}

void esp_aes_gdma_free(void)
{
    gdma_ll_tx_disconnect_from_periph(&GDMA, DMA_SEC_CHANNEL);
    gdma_ll_rx_disconnect_from_periph(&GDMA, DMA_SEC_CHANNEL);

    /* TBD: free interrupt */

    // disable gdma clock
    gdma_ll_enable_clock(&GDMA, false);

    // disable APB for GDMA registers
    periph_ll_disable_clk_set_rst(PERIPH_GDMA_MODULE);
}

int esp_aes_dma_start(const lldesc_t *input, const lldesc_t *output)
{
    gdma_ll_tx_disconnect_from_periph(&GDMA, DMA_SEC_CHANNEL);
    gdma_ll_rx_disconnect_from_periph(&GDMA, DMA_SEC_CHANNEL);

    esp_aes_gdma_init();

    gdma_ll_tx_disconnect_from_periph(&GDMA, DMA_SEC_CHANNEL);
    gdma_ll_tx_connect_to_periph(&GDMA, DMA_SEC_CHANNEL, GDMA_TRIG_PERIPH_AES, SOC_GDMA_TRIG_PERIPH_AES0);

    /* Reset RX channel to ensure a known state */
    gdma_ll_rx_reset_channel(&GDMA, DMA_SEC_CHANNEL);

    gdma_start((intptr_t)input, (intptr_t)output);

    return 0;
}

void esp_aes_dma_free(void)
{
    esp_aes_gdma_free();
}

bool esp_aes_dma_done(const lldesc_t *output)
{
    return (output->owner == 0);
}
