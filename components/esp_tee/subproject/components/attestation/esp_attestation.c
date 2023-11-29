/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <inttypes.h>

#include "esp_log.h"
#include "esp_err.h"

#include "esp_attestation.h"
#include "esp_attestation_utils.h"

#include "json_generator.h"

#include "sdkconfig.h"

#define ESP_ATT_TK_SIGN_MAX_SIZE  (192)

static const char *TAG = "esp_attestation";

/* ---------------------------------------------- Interface APIs ------------------------------------------------- */

SLIST_HEAD(esp_att_sw_claim_list, _esp_att_sw_claim_list) sw_claim_data = SLIST_HEAD_INITIALIZER(sw_claim_data);

static esp_att_sw_claim_list_t *create_sw_claim_entry(esp_att_part_metadata_t *metadata)
{
    esp_att_sw_claim_list_t *sw_claim_entry = calloc(1, sizeof(esp_att_sw_claim_list_t));
    if (sw_claim_entry == NULL) {
        ESP_LOGE(TAG, "Failed to allocate claim data!");
        return NULL;
    }
    memcpy(&sw_claim_entry->metadata, metadata, sizeof(esp_att_part_metadata_t));
    return sw_claim_entry;
}

static const char *str_from_fw_type(esp_att_part_type_t fw, size_t *length)
{
    if (fw >= ESP_ATT_PART_TYPE_MAX) {
        if (length) {
            *length = SIZE_MAX;
        }
        return NULL;
    }
    static const char *fw_type_str[] = {"bootloader", "tee", "app", "other"};
    if (length) {
        *length = strlen(fw_type_str[fw]);
    }
    return fw_type_str[fw];
}

static esp_err_t populate_sw_claim_data(void)
{
    esp_att_part_metadata_t metadata = {};
    esp_att_sw_claim_list_t *claim = NULL;

    esp_err_t err = esp_att_utils_get_btl_claim_data(&metadata);
    if (err != ESP_OK) {
        return err;
    }

    SLIST_INIT(&sw_claim_data);

    claim = create_sw_claim_entry(&metadata);
    SLIST_INSERT_HEAD(&sw_claim_data, claim, next);

    err = esp_att_utils_get_app_claim_data(&metadata);
    if (err != ESP_OK) {
        return err;
    }

    claim = create_sw_claim_entry(&metadata);
    SLIST_INSERT_HEAD(&sw_claim_data, claim, next);

    /* TODO: Decide the error handling strategy when building with No TEE */
    err = esp_att_utils_get_tee_claim_data(&metadata);
    if (err != ESP_OK) {
        return err;
    }

    claim = create_sw_claim_entry(&metadata);
    SLIST_INSERT_HEAD(&sw_claim_data, claim, next);

    return err;
}

esp_err_t esp_att_generate_token(const uint32_t nonce, const uint32_t client_id, uint8_t *token_buf,
                                 const size_t token_buf_size, uint32_t *token_len)
{
    if (token_buf == NULL || token_buf_size == 0 || token_len == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = populate_sw_claim_data();
    if (err != ESP_OK || SLIST_EMPTY(&sw_claim_data)) {
        ESP_LOGE(TAG, "Failed to fetch S/W claim data!");
        return err;
    }

    esp_att_ecdsa_keypair_t keypair = {};
    err = esp_att_utils_ecdsa_gen_keypair_secp256r1(&keypair);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to generate ECDSA key-pair!");
        return err;
    }

    memset(token_buf, 0x00, token_buf_size);

    json_gen_str_t jstr;
    json_gen_str_start(&jstr, (char *)token_buf, token_buf_size, NULL, NULL);
    json_gen_start_object(&jstr);

    /* Pushing the Header object */
    char *hdr_json = NULL;
    /* NOTE: Token header is not yet configurable */
    err = esp_att_utils_header_to_json(NULL, &hdr_json);
    if (err != ESP_OK || hdr_json == NULL) {
        ESP_LOGE(TAG, "Failed to format the token header as JSON!");
        return err;
    }
    json_gen_push_object_str(&jstr, "header", hdr_json);

    esp_att_sw_claim_list_t *claim = NULL;
    char *claim_json = NULL;

    /* Pushing the EAT object */
    json_gen_push_object(&jstr, "eat");

    json_gen_obj_set_int(&jstr, "nonce", nonce);
    json_gen_obj_set_int(&jstr, "client_id", client_id);

    json_gen_push_object(&jstr, "sw_claims");
    SLIST_FOREACH(claim, &sw_claim_data, next) {
        err = esp_att_utils_metadata_to_json(&claim->metadata, &claim_json);
        if (err != ESP_OK || claim_json == NULL) {
            ESP_LOGE(TAG, "Failed to format the FW metadata to JSON!");
            return err;
        }

        json_gen_push_object_str(&jstr, (char *)str_from_fw_type(claim->metadata.type, NULL), claim_json);
        free(claim_json);
    }
    json_gen_pop_object(&jstr);

    char *pubkey_x_hexstr = NULL, *pubkey_y_hexstr = NULL;
    err = esp_att_utils_ecdsa_get_pubkey(&keypair, &pubkey_x_hexstr, &pubkey_y_hexstr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get public key!");
        return err;
    }

    json_gen_push_object(&jstr, "public_key");
    json_gen_obj_set_string(&jstr, "x", pubkey_x_hexstr);
    json_gen_obj_set_string(&jstr, "y", pubkey_y_hexstr);
    json_gen_pop_object(&jstr);

    /* Popping the EAT object */
    json_gen_pop_object(&jstr);

    json_gen_end_object(&jstr);
    int tk_json_len = json_gen_str_end(&jstr);

    char *sign_r_hexstr = NULL, *sign_s_hexstr = NULL;

    err = esp_att_utils_ecdsa_get_sign(&keypair, (uint8_t *)token_buf, tk_json_len - 1, &sign_r_hexstr, &sign_s_hexstr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to sign token!");
        return err;
    }

    token_buf[tk_json_len - 1] = '.';

    json_gen_str_start(&jstr, (char *)(token_buf + tk_json_len), ESP_ATT_TK_SIGN_MAX_SIZE, NULL, NULL);
    json_gen_start_object(&jstr);

    json_gen_push_object(&jstr, "sign");
    json_gen_obj_set_string(&jstr, "r", sign_r_hexstr);
    json_gen_obj_set_string(&jstr, "s", sign_s_hexstr);
    json_gen_pop_object(&jstr);

    json_gen_end_object(&jstr);
    int tk_sign_len = json_gen_str_end(&jstr);

    *token_len = tk_json_len + tk_sign_len;

    free(pubkey_x_hexstr);
    free(pubkey_y_hexstr);
    free(sign_r_hexstr);
    free(sign_s_hexstr);

    while (!SLIST_EMPTY(&sw_claim_data)) {
        claim = SLIST_FIRST(&sw_claim_data);
        SLIST_REMOVE_HEAD(&sw_claim_data, next);
        free(claim);
    }
    return ESP_OK;
}
