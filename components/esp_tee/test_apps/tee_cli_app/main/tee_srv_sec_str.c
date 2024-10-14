/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_console.h"
#include "argtable3/argtable3.h"

#include "mbedtls/ecp.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"

#include "esp_tee_sec_storage.h"
#include "example_tee_srv.h"

#define SHA256_DIGEST_SZ         (32)
#define ECDSA_SECP256R1_KEY_LEN  (32)

static const char *TAG = "tee_sec_stg";

static esp_err_t hexstr_to_hexbuf(const char *hexstr, size_t hexstr_len, void *hexbuf, size_t hexbuf_sz)
{
    if (hexstr == NULL || hexbuf == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (hexstr_len == 0 || hexbuf_sz < (hexstr_len / 2)) {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint8_t *const_bytes = (const uint8_t *)hexstr;
    uint8_t *bytes = (uint8_t *)hexbuf;

    for (size_t i = 0; i < hexstr_len; i += 2) {
        uint8_t upper_nibble = (const_bytes[i] >= 'a') ? (const_bytes[i] - 'a' + 10) : (const_bytes[i] - '0');
        uint8_t lower_nibble = (const_bytes[i + 1] >= 'a') ? (const_bytes[i + 1] - 'a' + 10) : (const_bytes[i + 1] - '0');

        bytes[i / 2] = (upper_nibble << 4) | (lower_nibble);
    }

    return ESP_OK;
}

static esp_err_t hexbuf_to_hexstr(const void *hexbuf, size_t hexbuf_sz, char *hexstr, size_t hexstr_len)
{
    if (hexbuf == NULL || hexstr == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (hexbuf_sz == 0 || hexstr_len < (hexbuf_sz * 2 + 1)) {
        return ESP_ERR_INVALID_SIZE;
    }

    const uint8_t *bytes = (const uint8_t *)hexbuf;

    for (size_t i = 0; i < hexbuf_sz; i++) {
        for (int shift = 0; shift < 2; shift++) {
            uint8_t nibble = (bytes[i] >> (shift ? 0 : 4)) & 0x0F;
            if (nibble < 10) {
                hexstr[i * 2 + shift] = '0' + nibble;
            } else {
                hexstr[i * 2 + shift] = 'a' + nibble - 10;
            }
        }
    }
    hexstr[hexbuf_sz * 2] = '\0';

    return ESP_OK;
}

static esp_err_t verify_ecdsa_secp256r1_sign(const uint8_t *digest, size_t len, const esp_tee_sec_storage_pubkey_t *pubkey, const esp_tee_sec_storage_sign_t *sign)
{
    if (pubkey == NULL || digest == NULL || sign == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (len == 0) {
        return ESP_ERR_INVALID_SIZE;
    }

    esp_err_t err = ESP_FAIL;

    mbedtls_mpi r, s;
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    mbedtls_ecdsa_context ecdsa_context;
    mbedtls_ecdsa_init(&ecdsa_context);

    int ret = mbedtls_ecp_group_load(&ecdsa_context.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP256R1);
    if (ret != 0) {
        goto exit;
    }

    size_t plen = mbedtls_mpi_size(&ecdsa_context.MBEDTLS_PRIVATE(grp).P);

    ret = mbedtls_mpi_read_binary(&r, sign->sign_r, plen);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_read_binary(&s, sign->sign_s, plen);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X), pubkey->pub_x, plen);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y), pubkey->pub_y, plen);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_mpi_lset(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), 1);
    if (ret != 0) {
        goto exit;
    }

    ret = mbedtls_ecdsa_verify(&ecdsa_context.MBEDTLS_PRIVATE(grp), digest, len, &ecdsa_context.MBEDTLS_PRIVATE(Q), &r, &s);
    if (ret != 0) {
        goto exit;
    }

    err = ESP_OK;

exit:
    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    mbedtls_ecdsa_free(&ecdsa_context);

    return err;
}

static struct {
    struct arg_str *msg;
    struct arg_end *end;
} cmd_get_msg_sha256_args;

static int get_msg_sha256(int argc, char **argv)
{
    int nerrors = arg_parse(argc, argv, (void **) &cmd_get_msg_sha256_args);
    if (nerrors != 0) {
        arg_print_errors(stderr, cmd_get_msg_sha256_args.end, argv[0]);
        return ESP_ERR_INVALID_ARG;
    }

    const char *msg = (const char *)cmd_get_msg_sha256_args.msg->sval[0];

    uint8_t msg_digest[SHA256_DIGEST_SZ];
    int ret = mbedtls_sha256((const unsigned char *)msg, strlen(msg), msg_digest, false);
    if (ret != 0) {
        ESP_LOGE(TAG, "Failed to calculate message hash!");
        return ESP_FAIL;
    }

    size_t digest_hexstr_len = SHA256_DIGEST_SZ * 2 + 1;
    char *digest_hexstr = calloc(digest_hexstr_len, sizeof(char));
    if (digest_hexstr == NULL) {
        return ESP_ERR_NO_MEM;
    }

    hexbuf_to_hexstr(msg_digest, sizeof(msg_digest), digest_hexstr, digest_hexstr_len);
    ESP_LOGI(TAG, "Message digest (SHA256) -\n%s", digest_hexstr);
    free(digest_hexstr);

    return ESP_OK;
}

void register_cmd_msg_sha256(void)
{
    cmd_get_msg_sha256_args.msg = arg_str1(NULL, NULL, "\"<msg>\"", "Message for SHA256 digest calculation");
    cmd_get_msg_sha256_args.end = arg_end(2);

    const esp_console_cmd_t cmd_get_msg_sha256 = {
        .command = "get_msg_sha256",
        .help = "Get the SHA256 digest for the given message",
        .hint = NULL,
        .func = &get_msg_sha256,
        .argtable = &cmd_get_msg_sha256_args,
    };

    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd_get_msg_sha256));
}

static struct {
    struct arg_int *slot_id;
    struct arg_str *msg_sha256;
    struct arg_end *end;
} tee_sec_stg_args;

static int tee_sec_stg_sign_verify(int argc, char **argv)
{
    int nerrors = arg_parse(argc, argv, (void **) &tee_sec_stg_args);
    if (nerrors != 0) {
        arg_print_errors(stderr, tee_sec_stg_args.end, argv[0]);
        return ESP_ERR_INVALID_ARG;
    }

    const char *msg_sha256 = (const char *)tee_sec_stg_args.msg_sha256->sval[0];
    size_t msg_sha256_len = strnlen(msg_sha256, SHA256_DIGEST_SZ * 2 + 1);
    if (msg_sha256_len != SHA256_DIGEST_SZ * 2) {
        ESP_LOGE(TAG, "Invalid input digest!");
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t digest[SHA256_DIGEST_SZ] = {};
    hexstr_to_hexbuf(msg_sha256, msg_sha256_len, digest, sizeof(digest));

    esp_err_t err = ESP_FAIL;
    uint16_t slot_id = (uint16_t)tee_sec_stg_args.slot_id->ival[0];

    err = esp_tee_sec_storage_init();
    if (err != ESP_OK) {
        goto exit;
    }

    err = esp_tee_sec_storage_clear_slot(slot_id);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to clear slot %d!", slot_id);
        goto exit;
    }

    err = esp_tee_sec_storage_gen_key(slot_id, ESP_SEC_STG_KEY_ECDSA_SECP256R1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to generate keypair!");
        goto exit;
    }

    esp_tee_sec_storage_sign_t sign = {};
    err = esp_tee_sec_storage_get_signature(slot_id, digest, sizeof(digest), &sign);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to generate signature!");
        goto exit;
    }

    size_t sign_hexstr_len = (ECDSA_SECP256R1_KEY_LEN * 2) * 2 + 1;
    char *sign_hexstr = calloc(sign_hexstr_len, sizeof(char));
    if (sign_hexstr == NULL) {
        err = ESP_ERR_NO_MEM;
        goto exit;
    }

    hexbuf_to_hexstr(&sign, sizeof(sign), sign_hexstr, sign_hexstr_len);
    ESP_LOGI(TAG, "Generated signature -\n%s", sign_hexstr);
    free(sign_hexstr);

    esp_tee_sec_storage_pubkey_t pubkey = {};
    err = esp_tee_sec_storage_get_pubkey(slot_id, &pubkey);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to fetch public-key!");
        goto exit;
    }

    size_t pubkey_hexstr_len = (ECDSA_SECP256R1_KEY_LEN * 2) * 2 + 1;
    char *pubkey_hexstr = calloc(pubkey_hexstr_len, sizeof(char));
    if (pubkey_hexstr == NULL) {
        err = ESP_ERR_NO_MEM;
        goto exit;
    }

    hexbuf_to_hexstr(&pubkey, sizeof(pubkey), pubkey_hexstr, pubkey_hexstr_len);
    ESP_LOGI(TAG, "Public key (Uncompressed) -\n04%s", pubkey_hexstr);
    free(pubkey_hexstr);

    err = verify_ecdsa_secp256r1_sign(digest, sizeof(digest), &pubkey, &sign);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to verify signature!");
        goto exit;
    }

    ESP_LOGI(TAG, "Signature verified successfully!");

exit:
    return err;
}

void register_srv_sec_stg(void)
{
    tee_sec_stg_args.slot_id = arg_int1(NULL, NULL, "<slot_id>", "TEE Secure storage slot storing the ecdsa-secp256r1 keypair");
    tee_sec_stg_args.msg_sha256 = arg_str1(NULL, NULL, "<msg_sha256>", "SHA256 digest of the message to be signed and verified");
    tee_sec_stg_args.end = arg_end(2);

    const esp_console_cmd_t tee_sec_stg = {
        .command = "tee_sec_stg",
        .help = "Execute the TEE secure storage example workflow - \n"
        " 1. Create and securely store a ecdsa-secp256r1 keypair in a protected memory space i.e. the secure storage partition \n"
        " 2. Sign a message in the TEE (given its digest) using the ECDSA keypair stored in the given slot ID \n"
        " 3. Retrieve the ECDSA public key in the given slot ID and verify the signature in the REE\n",
        .hint = NULL,
        .func = &tee_sec_stg_sign_verify,
        .argtable = &tee_sec_stg_args,
    };

    ESP_ERROR_CHECK(esp_console_cmd_register(&tee_sec_stg));
}
