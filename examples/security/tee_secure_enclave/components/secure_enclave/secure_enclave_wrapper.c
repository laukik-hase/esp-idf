/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "secure_service_num.h"
#include "esp_tee.h"
#include "esp_err.h"
#include "esp_secure_enclave.h"

void esp_secure_enclave_init(void)
{
    esp_tee_service_call(1, SS_ESP_SECURE_ENCLAVE_INIT);
}

int esp_secure_enclave_gen_key(uint16_t slot_id)
{
    return esp_tee_service_call(2, SS_ESP_SECURE_ENCLAVE_GEN_KEY, slot_id);
}

int esp_secure_enclave_get_signature(uint16_t slot_id, uint8_t *hash, size_t hlen, uint8_t *out_sign, size_t buf_len)
{
    return esp_tee_service_call(6, SS_ESP_SECURE_ENCLAVE_GET_SIGNATURE, slot_id, hash, hlen, out_sign, buf_len);
}

int esp_secure_enclave_get_pubkey(uint16_t slot_id, sec_enc_pubkey_t *pubkey)
{
    return esp_tee_service_call(3, SS_ESP_SECURE_ENCLAVE_GET_PUBKEY, slot_id, pubkey);
}
