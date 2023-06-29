/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "esp_tee.h"
#include "riscv/rv_utils.h"
#include "soc/hp_apm_reg.h"

/* Secure world memory map symbols. */
extern uint32_t __stack;
extern uint32_t _heap_start;
extern uint32_t _heap_end;
extern uint32_t _vector_table;
extern int esp_tee_service_dispatcher(int argc, va_list ap);

#define TEE_HEAP_SIZE (((uint32_t)&_heap_end - (uint32_t)&_heap_start) + 1)

/**
 * @brief  Configure TEE binary addresses in interfcae object 'esp_tee_app_config',
 *         that the app will use to interface with TEE.
 */
static void tee_init_app_config(void)
{
    /* TODO: these compatibility checks should be integrated with the bootloader
       to provide a fallback path
       IDF-??? */
    if (esp_tee_app_config.magic_word != ESP_TEE_CONFIG_MAGIC_WORD) {
        tee_printf("App does not contain a TEE configuration structure!\n");
        while (1) {} /* WDT will reset us */
    }

    if (esp_tee_app_config.api_major_version != ESP_TEE_API_MAJOR_VER) {
        tee_printf("App TEE version %d incompatible with TEE version %d\n",
                   esp_tee_app_config.api_major_version, ESP_TEE_API_MAJOR_VER);
        while (1) {}
    }

    /* Set the TEE binary addresses that the app will use to interface with TEE */
    esp_tee_app_config.world0_entry_addr = &esp_tee_service_dispatcher;
//    esp_tee_app_config.world0_secure_int = &_W0_NMIExceptionVector;
    /* Set the TEE minor version so the app can determine if all features are available at runtime */
    esp_tee_app_config.api_minor_version = ESP_TEE_API_MINOR_VER;
}

/**
 * @brief TEE initialization function called by bootloader at boot time.
 *        Performs secure world initialization before switching to non-secure world.
 */
void esp_tee_init(uint32_t w1_entry_addr)
{
    typedef void (*entry_t)(void) __attribute__((noreturn));
    entry_t entry = ((entry_t) w1_entry_addr);

    /* TEE compatibility check and App config data initialization. */
    tee_init_app_config();

    rv_utils_set_mtvec((uint32_t)&_vector_table);
    tee_printf("TEE starts...\n");
    tee_printf("Privilege level...0x%x\n", rv_utils_get_curr_priv_level());

    REG_SET_BIT(PLIC_UXINT_CONF_REG, BIT(0));
    RV_WRITE_CSR(mideleg, 0x1C11);
    RV_WRITE_CSR(mie, 0xffffff21);
    RV_WRITE_CSR(uie, 0xffffbfff);
    RV_SET_CSR(mstatus, MSTATUS_UIE);

    uint32_t mstat = RV_READ_CSR(mstatus);
    mstat |= MSTATUS_UIE;
    RV_WRITE_CSR(mstatus, mstat);

    tee_printf("TEE Init done!\n");
    tee_printf("Launching App...\n");
    asm volatile("ecall\n");
    asm volatile("fence\n");
    /* Switch to non-secure world and launch App. */
    (*entry)();
}
