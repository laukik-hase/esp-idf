/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <sys/queue.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SHA256_DIGEST_SZ             (32)
#define MAX_DIGEST_SZ                (32)

typedef enum {
    ESP_ATT_PART_TYPE_BOOTLOADER = 0,
    ESP_ATT_PART_TYPE_TEE        = 1,
    ESP_ATT_PART_TYPE_APP        = 2,
    ESP_ATT_PART_TYPE_OTHER      = 3,
    ESP_ATT_PART_TYPE_MAX        = 4,
} esp_att_part_type_t;

typedef enum {
    ESP_ATT_DIGEST_TYPE_SHA256 = 0,
} esp_att_part_digest_type_t;

typedef struct {
    esp_att_part_digest_type_t type;
    uint8_t calc_digest[MAX_DIGEST_SZ];
    bool digest_validated;
    bool sign_verified;
    bool secure_padding;
} esp_att_part_digest_info_t;

typedef struct {
    uint16_t min_chip_rev;
    uint16_t max_chip_rev;
} esp_att_part_chip_rev_t;

typedef struct {
    esp_att_part_type_t type;
    char ver[32];
    char idf_ver[32];
    uint32_t secure_ver;
    esp_att_part_chip_rev_t part_chip_rev;
    esp_att_part_digest_info_t part_digest;
} esp_att_part_metadata_t;

typedef struct _esp_att_sw_claim_list {
    esp_att_part_metadata_t metadata;
    SLIST_ENTRY(_esp_att_sw_claim_list) next;
} esp_att_sw_claim_list_t;

typedef struct {
    uint32_t magic;
    char encr_alg[32];
    char sign_alg[32];
    uint16_t key_id;
} esp_att_token_hdr_t;


typedef struct {
    uint32_t nonce;
    uint32_t client_id;
    uint32_t device_ver;
    uint8_t device_id[SHA256_DIGEST_SZ];
    uint8_t instance_id[SHA256_DIGEST_SZ];
    char psa_cert_ref[32];
    uint8_t device_stat;
} esp_att_token_cfg_t;

/**
 * @brief
 *
 * @param nonce
 * @param client_id
 * @param psa_cert_ref
 * @param token_buf
 * @param token_buf_size
 * @param token_len
 *
 * @return esp_err_t
 */
esp_err_t esp_att_generate_token(const uint32_t nonce, const uint32_t client_id, const char *psa_cert_ref,
                                 uint8_t *token_buf, const size_t token_buf_size, uint32_t *token_len);

#ifdef __cplusplus
}
#endif
