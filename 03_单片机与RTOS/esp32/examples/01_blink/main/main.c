#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "blink";

void app_main(void)
{
    const gpio_num_t led_gpio = (gpio_num_t)CONFIG_BLINK_GPIO;
    int led_on = 0;

    gpio_config_t io_config = {
        .pin_bit_mask = 1ULL << led_gpio,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io_config));

    ESP_LOGI(TAG, "GPIO=%d, active_level=%d, period=%d ms",
             CONFIG_BLINK_GPIO,
             CONFIG_BLINK_ACTIVE_LEVEL,
             CONFIG_BLINK_PERIOD_MS);

    for (;;) {
        led_on = !led_on;
        const int output_level = led_on
                                     ? CONFIG_BLINK_ACTIVE_LEVEL
                                     : !CONFIG_BLINK_ACTIVE_LEVEL;

        ESP_ERROR_CHECK(gpio_set_level(led_gpio, output_level));
        ESP_LOGI(TAG, "LED %s", led_on ? "ON" : "OFF");
        vTaskDelay(pdMS_TO_TICKS(CONFIG_BLINK_PERIOD_MS));
    }
}
