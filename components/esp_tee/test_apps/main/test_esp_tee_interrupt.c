/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "unity.h"
#include "esp_tee.h"
#include "soc/world_controller_reg.h"
#include "secure_service_num.h"
#include "esp_log.h"

#ifdef __riscv
#include "riscv/csr.h"
#endif

extern void timer_test_init(bool for_ns_world);
extern void timer_test_deinit(void);
extern volatile uint32_t *get_ns_int_count(void);

static const char *TAG = "test_esp_tee_intr";

#if CONFIG_IDF_TARGET_ESP32S3

TEST_CASE("Test Secure interrupt in Non-Secure World", "[esp_tee][interrupt]")
{
    uint32_t val, world;
    volatile uint32_t lsecure_int_count = 0;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    /* Pass the variable to secure world to record the interrupt cvount. */
    esp_tee_service_call(2, SS_ESP_TEE_TEST_INT_COUNT, &lsecure_int_count);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "World switch failed");

    ESP_LOGI(TAG, "Secure timer init call");
    val = esp_tee_service_call(2, SS_TEE_TIMER_INIT, 1);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(0, val);
    TEST_ASSERT_MESSAGE((world == 2), "World switch failed");

    /* Secure timer initialized.
     * As secure timer interrupt will fire; CPU will switch to secure world.
     * Secure world ISR handler will be called, Secure ISR log can be observed on console.
     * After handling the secure interrupt, CPU will return to non-secure world
     * and resume this loop and wait for the next secure timer interrupt.
     * CPU will wait for TEE_TEST_INT_COUNT number of secure interrupts.
     */
    while (lsecure_int_count < TEE_TEST_INT_COUNT);

    /* After waiting for TEE_TEST_INT_COUNT secure interrupt,
     * disable the secure timer and assert the test status.
     */
    ESP_LOGI(TAG, "Secure timer deinit call");
    val = esp_tee_service_call(2, SS_TEE_TIMER_INIT, 0);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "World switch failed");
    TEST_ASSERT_EQUAL_UINT32(0, val);

    /* Assert the number of secure interrupt occurred again. */
    TEST_ASSERT_EQUAL_UINT32(TEE_TEST_INT_COUNT, lsecure_int_count);

    ESP_LOGI(TAG, "WORLD register value: IRAM - 0x%x | DRAM - 0x%x",
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG),
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_DRAM0_PIF_REG));
}

TEST_CASE("Test Secure interrupt in Secure World", "[esp_tee][interrupt]")
{
    uint32_t cnt, world;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    ESP_LOGI(TAG, "Enter in Secure World...");
    cnt = esp_tee_service_call(1, SS_ESP_TEE_SECURE_INT_TEST);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_EQUAL_UINT32(TEE_TEST_INT_COUNT, cnt);
    TEST_ASSERT_MESSAGE((world == 2), "World switch failed");
    ESP_LOGI(TAG, "Return from Secure World.");

    ESP_LOGI(TAG, "WORLD register value: IRAM - 0x%x | DRAM - 0x%x",
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG),
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_DRAM0_PIF_REG));
}

TEST_CASE("Test Non-secure interrupt in Secure World", "[esp_tee][interrupt]")
{
    uint32_t val, world;
    volatile uint32_t *volatile lns_int_count;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    /* Non-secure world timer initialization. */
    ESP_LOGI(TAG, "Timer initialization in non-secure world...");
    timer_test_init(false);

    lns_int_count = get_ns_int_count();

    /* After non-secure timer initialization,
     * CPU will switch to secure world by using a service call to test API.
     * CPU will wait in finite loop in secure world.
     * And as non-secure timer interrupt fires, CPU will switch to non-secure world.
     * Non-secure world ISR handler will be called, non-secure ISR log can be obsereved on console.
     * After handling the interrupt in non-secure world, CPU will switch back to secure world
     * and wait for the next timer interrupt.
     * In secure world CPU will wait for TEE_TEST_INT_COUNT non-secure interrupts.
     */
    ESP_LOGI(TAG, "Enter in Secure World...");
    val = esp_tee_service_call(2, SS_ESP_TEE_NON_SECURE_INT_TEST, lns_int_count);
    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "World switch failed");
    TEST_ASSERT_EQUAL_UINT32(0, val);

    ESP_LOGI(TAG, "Return from Secure World.");

    ESP_LOGI(TAG, "WORLD register value: IRAM - 0x%x | DRAM - 0x%x",
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG),
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_DRAM0_PIF_REG));

    /* CPU return from the secure world. Disabled the timer. */
    timer_test_deinit();
}

TEST_CASE("Test Non-secure interrupt in Non-Secure World", "[esp_tee][interrupt]")
{
    uint32_t world;

    world = READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG);
    TEST_ASSERT_MESSAGE((world == 2), "Current world is not W1");

    /* Non-secure world timer initialization. */
    ESP_LOGI(TAG, "Timer initialization in non-secure world...");
    timer_test_init(true);

    ESP_LOGI(TAG, "WORLD register value: IRAM - 0x%x | DRAM - 0x%x",
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_IRAM0_REG),
             (unsigned int)READ_PERI_REG(WCL_CORE_0_WORLD_DRAM0_PIF_REG));

    /* Disabled the timer. */
    timer_test_deinit();
}

#elif CONFIG_IDF_TARGET_ESP32C6

TEST_CASE("esp_tee tee interrupt test:: Secure interrupt in Non-Secure World", "[esp_tee]")
{
    uint32_t val, world;
    volatile uint32_t lsecure_int_count = 0;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not NS");

    /* Pass the variable to secure world to record the interrupt cvount. */
    esp_tee_service_call(2, TEE_TEST_SEC_INT_COUNT, &lsecure_int_count);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "World switch failed");

    printf("Secure timer init call:\n");
    val = esp_tee_service_call(2, TEE_TEST_SEC_SRV_TIMER_INIT, 1);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(0, val);
    TEST_ASSERT_MESSAGE((world == 0), "World switch failed");

    /* Secure timer initialized.
     * As secure timer interrupt will fire; CPU will switch to secure world.
     * Secure world ISR handler will be called, Secure ISR log can be observed on console.
     * After handling the secure interrupt, CPU will return to non-secure world
     * and resume this loop and wait for the next secure timer interrupt.
     * CPU will wait for TEE_TEST_INT_COUNT number of secure interrupts.
     */
    while (lsecure_int_count < TEE_TEST_INT_COUNT);

    /* After waiting for TEE_TEST_INT_COUNT secure interrupt,
     * disable the secure timer and assert the test status.
     */
    printf("Secure timer deinit call:\n");
    val = esp_tee_service_call(2, TEE_TEST_SEC_SRV_TIMER_INIT, 0);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "World switch failed");
    TEST_ASSERT_EQUAL_UINT32(0, val);

    /* Assert the number of secure interrupt occurred again. */
    TEST_ASSERT_EQUAL_UINT32(TEE_TEST_INT_COUNT, lsecure_int_count);

    printf("Current privilege level :0x%x\n", (unsigned int)RV_READ_CSR(0xc10));
}

TEST_CASE("esp_tee tee interrupt test:: Secure interrupt in Secure World", "[esp_tee]")
{
    uint32_t cnt, world;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not NS");

    printf("Enter in Secure World...\n");
    cnt = esp_tee_service_call(1, TEE_TEST_SEC_SRV_SECURE_INT);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_EQUAL_UINT32(TEE_TEST_INT_COUNT, cnt);
    TEST_ASSERT_MESSAGE((world == 0), "World switch failed");
    printf("Return from Secure World.\n");

    printf("Current privilege level :0x%x\n", (unsigned int)RV_READ_CSR(0xc10));
}

TEST_CASE("esp_tee tee interrupt test:: Non-secure interrupt in Secure World", "[esp_tee]")
{
    uint32_t val, world;
    volatile uint32_t *volatile lns_int_count;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not NS");

    /* Non-secure world timer initialization. */
    printf("Timer initialization in non-secure world...\n");
    timer_test_init(false);

    lns_int_count = get_ns_int_count();

    /* After non-secure timer initialization,
     * CPU will switch to secure world by using a service call to test API.
     * CPU will wait in finite loop in secure world.
     * And as non-secure timer interrupt fires, CPU will switch to non-secure world.
     * Non-secure world ISR handler will be called, non-secure ISR log can be obsereved on console.
     * After handling the interrupt in non-secure world, CPU will switch back to secure world
     * and wait for the next timer interrupt.
     * In secure world CPU will wait for TEE_TEST_INT_COUNT non-secure interrupts.
     */
    printf("Enter in Secure World...\n");
    val = esp_tee_service_call(2, TEE_TEST_SEC_SRV_NON_SECURE_INT, lns_int_count);
    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "World switch failed");
    TEST_ASSERT_EQUAL_UINT32(0, val);

    printf("Return from Secure World.\n");

    printf("Current privilege level :0x%x\n", (unsigned int)RV_READ_CSR(0xc10));

    /* CPU return from the secure world. Disabled the timer. */
    timer_test_deinit();
}

TEST_CASE("esp_tee tee interrupt test:: Non-secure interrupt in Non-Secure World", "[esp_tee]")
{
    uint32_t world;

    world = RV_READ_CSR(0xc10);
    TEST_ASSERT_MESSAGE((world == 0), "Current world is not NS");

    /* Non-secure world timer initialization. */
    printf("Timer initialization in non-secure world...\n");
    timer_test_init(true);

    printf("Current privilege level :0x%x\n", (unsigned int)RV_READ_CSR(0xc10));

    /* Disabled the timer. */
    timer_test_deinit();
}

#endif
