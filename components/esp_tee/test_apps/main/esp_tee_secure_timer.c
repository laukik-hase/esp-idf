/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include <stdio.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_intr_alloc.h"
#include "driver/gptimer.h"
#include "esp_tee.h"
#include "esp_log.h"

static const char *TAG = "example";

/**
 * @brief A sample structure to pass events from the timer ISR to task
 *
 */
typedef struct {
    uint64_t event_count;
} example_queue_element_t;

static QueueHandle_t s_timer_queue;
gptimer_handle_t gptimer = NULL;

volatile uint32_t ns_int_count;

volatile uint32_t *get_ns_int_count(void)
{
    return &ns_int_count;
}

static bool IRAM_ATTR example_timer_on_alarm_cb(gptimer_handle_t timer,
        const gptimer_alarm_event_data_t *edata, void *user_data)
{
    BaseType_t high_task_awoken = pdFALSE;
    QueueHandle_t queue = (QueueHandle_t)user_data;
    // Retrieve count value and send to queue
    example_queue_element_t ele = {
        .event_count = edata->count_value
    };
    ns_int_count += 1;

    xQueueSendFromISR(queue, &ele, &high_task_awoken);
    // return whether we need to yield at the end of ISR
    return (high_task_awoken == pdTRUE);
}

/**
 * @brief Initialize timer group
 */
static void example_tg_timer_init(void)
{
    ns_int_count = 0;

    /* Select and initialize basic parameters of the timer */
    gptimer_config_t timer_config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000, // 1MHz, 1 tick=1us
    };
    ESP_ERROR_CHECK(gptimer_new_timer(&timer_config, &gptimer));

    gptimer_event_callbacks_t cbs = {
        .on_alarm = example_timer_on_alarm_cb,
    };
    ESP_ERROR_CHECK(gptimer_register_event_callbacks(gptimer, &cbs, s_timer_queue));

    ESP_ERROR_CHECK(gptimer_enable(gptimer));

    ESP_LOGI(TAG, "Start timer, auto-reload at alarm event");
    gptimer_alarm_config_t alarm_config2 = {
        .reload_count = 0,
        .alarm_count = 250000, // Alarm target = 250ms @ resolution 1MHz
        .flags.auto_reload_on_alarm = true,
    };
    ESP_ERROR_CHECK(gptimer_set_alarm_action(gptimer, &alarm_config2));
    ESP_ERROR_CHECK(gptimer_start(gptimer));
}

/**
 * The main task of this example program
 */
static void IRAM_ATTR timer_example_evt_task(void *arg)
{
    int record = 4;

    while (1) {
        example_queue_element_t ele;
        if (xQueueReceive(s_timer_queue, &ele, pdMS_TO_TICKS(2000))) {
            ESP_LOGI(TAG, "Timer reloaded, count=%llu", ele.event_count);
            record--;
        } else {
            ESP_LOGW(TAG, "Missed one count event");
        }
        if (!record) {
            break;
        }
    }
}

void timer_test_init(bool for_ns_world)
{
    s_timer_queue = xQueueCreate(10, sizeof(example_queue_element_t));

    if (!s_timer_queue) {
        ESP_LOGE(TAG, "Creating queue failed");
        return;
    }

    example_tg_timer_init();

    if (for_ns_world) {
        timer_example_evt_task(NULL);
    }
}

void timer_test_deinit(void)
{
    ESP_LOGI(TAG, "Stop timer");
    ESP_ERROR_CHECK(gptimer_stop(gptimer));

    ESP_LOGI(TAG, "Disable timer");
    ESP_ERROR_CHECK(gptimer_disable(gptimer));

    ESP_LOGI(TAG, "Delete timer");
    ESP_ERROR_CHECK(gptimer_del_timer(gptimer));

    if (s_timer_queue != NULL) {
        vQueueDelete(s_timer_queue);
        s_timer_queue = NULL;
    }
}
