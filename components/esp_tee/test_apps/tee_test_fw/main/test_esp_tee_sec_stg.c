/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <string.h>

#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_partition.h"

#include "mbedtls/ecp.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/sha256.h"

#include "esp_tee.h"
#include "esp_tee_sec_storage.h"
#include "secure_service_num.h"

#include "esp_random.h"

#include "unity.h"

/* Note: negative value here so that assert message prints a grep-able
   error hex value (mbedTLS uses -N for error codes) */
#define TEST_ASSERT_MBEDTLS_OK(X)  TEST_ASSERT_EQUAL_HEX32(0, -(X))

#define SHA256_DIGEST_SZ         (32)
#define ECDSA_SECP256R1_KEY_LEN  (32)

static const char *TAG = "test_esp_tee_sec_storage";

int verify_ecdsa_secp256r1_sign(const uint8_t *digest, size_t len, const esp_tee_sec_storage_pubkey_t *pubkey, const esp_tee_sec_storage_sign_t *sign)
{
    TEST_ASSERT_NOT_NULL(pubkey);
    TEST_ASSERT_NOT_NULL(digest);
    TEST_ASSERT_NOT_NULL(sign);
    TEST_ASSERT_NOT_EQUAL(0, len);

    mbedtls_mpi r, s;
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    mbedtls_ecdsa_context ecdsa_context;
    mbedtls_ecdsa_init(&ecdsa_context);

    TEST_ASSERT_MBEDTLS_OK(mbedtls_ecp_group_load(&ecdsa_context.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP256R1));
    size_t plen = mbedtls_mpi_size(&ecdsa_context.MBEDTLS_PRIVATE(grp).P);

    TEST_ASSERT_MBEDTLS_OK(mbedtls_mpi_read_binary(&r, sign->sign_r, plen));
    TEST_ASSERT_MBEDTLS_OK(mbedtls_mpi_read_binary(&s, sign->sign_s, plen));
    TEST_ASSERT_MBEDTLS_OK(mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X), pubkey->pub_x, plen));
    TEST_ASSERT_MBEDTLS_OK(mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y), pubkey->pub_y, plen));
    TEST_ASSERT_MBEDTLS_OK(mbedtls_mpi_lset(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), 1));
    TEST_ASSERT_MBEDTLS_OK(mbedtls_ecdsa_verify(&ecdsa_context.MBEDTLS_PRIVATE(grp), digest, len, &ecdsa_context.MBEDTLS_PRIVATE(Q), &r, &s));

    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    mbedtls_ecdsa_free(&ecdsa_context);

    return 0;
}

TEST_CASE("Test TEE Secure Storage - Sign and Verify with all key-slot IDs", "[secure_storage]")
{
    const size_t buf_sz = 16 * 1024 + 6;  // NOTE: Not an exact multiple of SHA block size
    unsigned char *message = heap_caps_malloc(buf_sz, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    TEST_ASSERT_NOT_NULL(message);

    esp_fill_random(message, buf_sz);

    uint8_t msg_digest[SHA256_DIGEST_SZ];
    TEST_ASSERT_MBEDTLS_OK(mbedtls_sha256(message, buf_sz, msg_digest, false));
    free(message);

    TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_init());

    for (uint16_t slot_id = 0; slot_id <= MAX_SEC_STG_SLOT_ID; slot_id++) {
        ESP_LOGI(TAG, "Slot ID: %u", slot_id);
        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_clear_slot(slot_id));
        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_gen_key(slot_id));

        esp_tee_sec_storage_sign_t sign = {};
        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_get_signature(slot_id, msg_digest, sizeof(msg_digest), &sign));

        esp_tee_sec_storage_pubkey_t pubkey = {};
        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_get_pubkey(slot_id, &pubkey));

        ESP_LOGI(TAG, "Verifying generated signature...");
        TEST_ASSERT_EQUAL(0, verify_ecdsa_secp256r1_sign(msg_digest, sizeof(msg_digest), &pubkey, &sign));

        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_clear_slot(slot_id));
        TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_is_slot_empty(slot_id));
    }
}

TEST_CASE("Test TEE Secure Storage - Invalid key-slot IDs", "[secure_storage]")
{
    TEST_ASSERT_EQUAL(0, esp_tee_sec_storage_init());

    uint16_t slot_id = MAX_SEC_STG_SLOT_ID + 1;
    TEST_ASSERT_NOT_EQUAL(0, esp_tee_sec_storage_gen_key(slot_id));

    slot_id = MIN_SEC_STG_SLOT_ID - 1;
    TEST_ASSERT_NOT_EQUAL(0, esp_tee_sec_storage_gen_key(slot_id));
}

TEST_CASE("Test TEE Secure Storage - Corruption from non-secure world", "[secure_storage_neg]")
{
    const esp_partition_t *tee_sec_stg = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_TEE_SEC_STORAGE, NULL);
    TEST_ASSERT_NOT_NULL(tee_sec_stg);

    uint8_t buf_w[128];
    memset(buf_w, 0xA5, sizeof(buf_w));
    TEST_ESP_OK(esp_partition_write(tee_sec_stg, 0x00, buf_w, sizeof(buf_w)));

    uint8_t buf_r[128];
    memset(buf_r, 0x00, sizeof(buf_r));
    TEST_ESP_OK(esp_partition_read(tee_sec_stg, 0x00, buf_r, sizeof(buf_r)));
    ESP_LOG_BUFFER_HEXDUMP(TAG, buf_r, sizeof(buf_r), ESP_LOG_INFO);

    TEST_FAIL_MESSAGE("Permission violation interrupt should have been generated");
}
