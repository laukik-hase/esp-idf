/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Unlicense OR CC0-1.0
 */
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

#include "esp_log.h"
#include "esp_tee.h"
#include "esp_tee_test.h"
#include "aes/esp_aes.h"
#include "secure_service_num.h"
#include "esp_flash.h"
#include "esp_partition.h"
#include "esp_random.h"

#include "mbedtls/ecp.h"
#include "mbedtls/ecdsa.h"
#include "esp_log.h"
#include "esp_secure_enclave.h"

#define MAX_ECDSA_SUPPORTED_KEY_LEN         32

uint8_t hash[32] = {1};

void test_mbedtls_verify(uint8_t *hash, uint8_t *r_comp, uint8_t *s_comp, uint8_t *pubx, uint8_t *puby)
{
    mbedtls_mpi r, s;

    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    mbedtls_ecdsa_context ecdsa_context;
    mbedtls_ecdsa_init(&ecdsa_context);

    mbedtls_ecp_group_load(&ecdsa_context.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP256R1);
    size_t plen = mbedtls_mpi_size(&ecdsa_context.MBEDTLS_PRIVATE(grp).P);

    mbedtls_mpi_read_binary(&r, r_comp, plen);
    mbedtls_mpi_read_binary(&s, s_comp, plen);

    mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X), pubx, plen);
    mbedtls_mpi_read_binary(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y), puby, plen);
    mbedtls_mpi_lset(&ecdsa_context.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), 1);

    if (mbedtls_ecdsa_verify(&ecdsa_context.MBEDTLS_PRIVATE(grp), hash, 32, &ecdsa_context.MBEDTLS_PRIVATE(Q), &r, &s) == 0) {
        printf("[+] Verification passed\n");
    } else {
        printf("[-] Verification failed\n");
    }

    mbedtls_mpi_free(&r);
    mbedtls_mpi_free(&s);
    mbedtls_ecdsa_free(&ecdsa_context);
}

void app_main(void)
{
    printf("\nExample to perform secure enclave operations\n");
    uint8_t sign[128] = {0};
    esp_secure_enclave_init();
    esp_secure_enclave_gen_key(0);
    esp_secure_enclave_get_signature(0, hash, 32, sign, 64);

    printf("Generated signature:\n");
    for (int i = 0; i < 64; i++) {
        printf("0x%02x ", sign[i]);
    }

    printf("\n\n");

    sec_enc_pubkey_t pubkey = {0};

    esp_secure_enclave_get_pubkey(0, &pubkey);

    test_mbedtls_verify(hash, &sign[0], &sign[32], pubkey.pub_x, pubkey.pub_y);
}
