#include <inttypes.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "button";
static QueueHandle_t s_button_event_queue;

// cppcheck-suppress constParameterCallback
static void button_isr_handler(void *arg)
{
    const gpio_num_t gpio = (gpio_num_t)(intptr_t)arg;
    BaseType_t higher_priority_task_woken = pdFALSE;

    xQueueSendFromISR(s_button_event_queue, &gpio, &higher_priority_task_woken);
    portYIELD_FROM_ISR(higher_priority_task_woken);
}

static void button_task(void *arg)
{
    gpio_num_t gpio;
    uint32_t press_count = 0;

    for (;;) {
        if (xQueueReceive(s_button_event_queue, &gpio, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        /* The ISR reports the edge; the task performs time-consuming debounce. */
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BUTTON_DEBOUNCE_MS));

        if (gpio_get_level(gpio) == 0) {
            ++press_count;
            ESP_LOGI(TAG, "confirmed press on GPIO%d, count=%" PRIu32,
                     (int)gpio, press_count);

            /* Wait for release so one long press is counted only once. */
            while (gpio_get_level(gpio) == 0) {
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }

        /* Discard bounce edges accumulated during debounce/release handling. */
        while (xQueueReceive(s_button_event_queue, &gpio, 0) == pdTRUE) {
        }
    }
}

void app_main(void)
{
    const gpio_num_t button_gpio = (gpio_num_t)CONFIG_BUTTON_GPIO;

    s_button_event_queue = xQueueCreate(10, sizeof(gpio_num_t));
    if (s_button_event_queue == NULL) {
        ESP_LOGE(TAG, "failed to create button event queue");
        return;
    }

    gpio_config_t input_config = {
        .pin_bit_mask = 1ULL << button_gpio,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&input_config));

    /*
     * Flags=0 means the per-pin ISR does not need IRAM_ATTR.
     * If ESP_INTR_FLAG_IRAM is used, all ISR code/data must meet IRAM rules.
     */
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(
        button_gpio, button_isr_handler, (void *)(intptr_t)button_gpio));

    const BaseType_t task_created = xTaskCreate(
        button_task, "button_task", 3072, NULL, 5, NULL);
    if (task_created != pdPASS) {
        ESP_LOGE(TAG, "failed to create button task");
        ESP_ERROR_CHECK(gpio_isr_handler_remove(button_gpio));
        return;
    }

    ESP_LOGI(TAG, "connect GPIO%d to GND through a push button",
             CONFIG_BUTTON_GPIO);
}
