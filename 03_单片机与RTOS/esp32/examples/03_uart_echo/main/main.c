#include <ctype.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define ECHO_UART_PORT UART_NUM_1
#define RX_BUFFER_SIZE 1024
#define READ_BUFFER_SIZE 128

static const char *TAG = "uart_echo";

static void uart_echo_task(void *arg)
{
    uint8_t data[READ_BUFFER_SIZE];

    for (;;) {
        const int length = uart_read_bytes(
            ECHO_UART_PORT, data, sizeof(data), pdMS_TO_TICKS(1000));

        if (length < 0) {
            ESP_LOGE(TAG, "uart_read_bytes failed");
            continue;
        }
        if (length == 0) {
            continue;
        }

        for (int i = 0; i < length; ++i) {
            data[i] = (uint8_t)toupper((unsigned char)data[i]);
        }

        const int written = uart_write_bytes(ECHO_UART_PORT, data, length);
        if (written != length) {
            ESP_LOGW(TAG, "short write: requested=%d, written=%d",
                     length, written);
        }
        ESP_LOGI(TAG, "received %d byte(s)", length);
    }
}

void app_main(void)
{
    const uart_config_t uart_config = {
        .baud_rate = CONFIG_ECHO_UART_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    ESP_ERROR_CHECK(uart_driver_install(
        ECHO_UART_PORT, RX_BUFFER_SIZE, 0, 0, NULL, 0));
    ESP_ERROR_CHECK(uart_param_config(ECHO_UART_PORT, &uart_config));
    ESP_ERROR_CHECK(uart_set_pin(
        ECHO_UART_PORT,
        CONFIG_ECHO_UART_TX_GPIO,
        CONFIG_ECHO_UART_RX_GPIO,
        UART_PIN_NO_CHANGE,
        UART_PIN_NO_CHANGE));

    const BaseType_t created = xTaskCreate(
        uart_echo_task, "uart_echo", 3072, NULL, 5, NULL);
    if (created != pdPASS) {
        ESP_LOGE(TAG, "failed to create UART echo task");
        ESP_ERROR_CHECK(uart_driver_delete(ECHO_UART_PORT));
        return;
    }

    ESP_LOGI(TAG, "UART1 ready: TX=GPIO%d RX=GPIO%d baud=%d",
             CONFIG_ECHO_UART_TX_GPIO,
             CONFIG_ECHO_UART_RX_GPIO,
             CONFIG_ECHO_UART_BAUD_RATE);
}
