#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define I2C_PROBE_TIMEOUT_MS 20
#define I2C_FIRST_7BIT_ADDRESS 0x08
#define I2C_LAST_7BIT_ADDRESS 0x77

#if CONFIG_SCANNER_USE_INTERNAL_PULLUP
#define SCANNER_ENABLE_INTERNAL_PULLUP true
#else
#define SCANNER_ENABLE_INTERNAL_PULLUP false
#endif

static const char *TAG = "i2c_scanner";

static unsigned scan_bus(i2c_master_bus_handle_t bus)
{
    unsigned found = 0;
    bool bus_timeout_reported = false;

    for (uint16_t address = I2C_FIRST_7BIT_ADDRESS;
         address <= I2C_LAST_7BIT_ADDRESS;
         ++address) {
        const esp_err_t err =
            i2c_master_probe(bus, address, I2C_PROBE_TIMEOUT_MS);

        if (err == ESP_OK) {
            ESP_LOGI(TAG, "device found at 7-bit address 0x%02X", address);
            ++found;
        } else if (err == ESP_ERR_NOT_FOUND) {
            /* NACK is the normal result for an unused address. */
        } else if (err == ESP_ERR_TIMEOUT && !bus_timeout_reported) {
            ESP_LOGE(TAG,
                     "bus timeout; check GND, SDA/SCL wiring and pull-ups");
            bus_timeout_reported = true;
        } else if (err != ESP_ERR_TIMEOUT) {
            ESP_LOGW(TAG, "probe 0x%02X failed: %s",
                     address, esp_err_to_name(err));
        }
    }

    return found;
}

void app_main(void)
{
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = CONFIG_SCANNER_I2C_SDA_GPIO,
        .scl_io_num = CONFIG_SCANNER_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = SCANNER_ENABLE_INTERNAL_PULLUP,
    };

    i2c_master_bus_handle_t bus = NULL;
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));

    ESP_LOGI(TAG, "I2C bus ready: SDA=GPIO%d SCL=GPIO%d internal_pullup=%d",
             CONFIG_SCANNER_I2C_SDA_GPIO,
             CONFIG_SCANNER_I2C_SCL_GPIO,
             SCANNER_ENABLE_INTERNAL_PULLUP);

    for (;;) {
        const unsigned found = scan_bus(bus);
        ESP_LOGI(TAG, "scan complete: %u device(s)", found);
        vTaskDelay(pdMS_TO_TICKS(CONFIG_SCANNER_PERIOD_MS));
    }
}
