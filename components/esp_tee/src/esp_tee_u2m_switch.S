/*
 * SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

    .balign 4
    .global _u2m_switch
    .type   _u2m_switch, @function
_u2m_switch:
     ecall
     fence
     ret
