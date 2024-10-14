/*
 * SPDX-FileCopyrightText: 2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief
 *
 */
void register_cmd_wifi(void);

/**
 * @brief
 *
 */
void register_srv_attestation(void);

/**
 * @brief
 *
 */
void register_srv_tee_ota(void);

/**
 * @brief
 *
 */
void register_srv_user_ota(void);

/**
 * @brief
 *
 */
void register_cmd_msg_sha256(void);

/**
 * @brief
 *
 */
void register_srv_sec_stg_gen_key(void);

/**
 * @brief
 *
 */
void register_srv_sec_stg_sign(void);

/**
 * @brief
 *
 */
void register_srv_sec_stg_encrypt(void);

/**
 * @brief
 *
 */
void register_srv_sec_stg_decrypt(void);


#ifdef __cplusplus
}
#endif
