#include <inttypes.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define FILTER_WINDOW_SIZE 8

typedef struct {
    uint32_t sequence;
    int32_t raw_value;
} sample_t;

typedef struct {
    uint32_t sequence;
    int32_t raw_value;
    int32_t average;
} result_t;

static const char *TAG = "pipeline";
static QueueHandle_t s_sample_queue;
static QueueHandle_t s_result_queue;
static TaskHandle_t s_producer_task;
static TaskHandle_t s_processor_task;
static TaskHandle_t s_logger_task;

static uint32_t xorshift32(uint32_t *state)
{
    uint32_t value = *state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

static void producer_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    uint32_t sequence = 0;
    uint32_t random_state = 0x1A2B3C4DU;

    for (;;) {
        const sample_t sample = {
            .sequence = sequence++,
            .raw_value = 2000 + (int32_t)(xorshift32(&random_state) % 401) - 200,
        };

        if (xQueueSend(
                s_sample_queue, &sample, pdMS_TO_TICKS(100)) != pdTRUE) {
            ESP_LOGW(TAG, "sample queue full; dropping sample %" PRIu32,
                     sample.sequence);
        }

        vTaskDelayUntil(
            &last_wake, pdMS_TO_TICKS(CONFIG_PIPELINE_SAMPLE_PERIOD_MS));
    }
}

static void processor_task(void *arg)
{
    int32_t window[FILTER_WINDOW_SIZE] = {0};
    size_t next_index = 0;
    size_t valid_count = 0;
    int64_t running_sum = 0;
    sample_t sample;

    for (;;) {
        if (xQueueReceive(s_sample_queue, &sample, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        if (valid_count < FILTER_WINDOW_SIZE) {
            ++valid_count;
        } else {
            running_sum -= window[next_index];
        }

        window[next_index] = sample.raw_value;
        running_sum += sample.raw_value;
        next_index = (next_index + 1) % FILTER_WINDOW_SIZE;

        const result_t result = {
            .sequence = sample.sequence,
            .raw_value = sample.raw_value,
            .average = (int32_t)(running_sum / (int64_t)valid_count),
        };

        if (xQueueSend(
                s_result_queue, &result, pdMS_TO_TICKS(100)) != pdTRUE) {
            ESP_LOGW(TAG, "result queue full; dropping result %" PRIu32,
                     result.sequence);
        }
    }
}

static void logger_task(void *arg)
{
    result_t result;
    uint32_t log_count = 0;

    for (;;) {
        if (xQueueReceive(s_result_queue, &result, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        ESP_LOGI(TAG, "seq=%" PRIu32 " raw=%" PRId32 " avg=%" PRId32,
                 result.sequence, result.raw_value, result.average);

        if (++log_count % 10 == 0) {
            ESP_LOGI(TAG,
                     "free_heap=%u, stack_high_water: producer=%u "
                     "processor=%u logger=%u",
                     (unsigned)esp_get_free_heap_size(),
                     (unsigned)uxTaskGetStackHighWaterMark(s_producer_task),
                     (unsigned)uxTaskGetStackHighWaterMark(s_processor_task),
                     (unsigned)uxTaskGetStackHighWaterMark(s_logger_task));
        }
    }
}

void app_main(void)
{
    s_sample_queue =
        xQueueCreate(CONFIG_PIPELINE_QUEUE_LENGTH, sizeof(sample_t));
    s_result_queue =
        xQueueCreate(CONFIG_PIPELINE_QUEUE_LENGTH, sizeof(result_t));

    if (s_sample_queue == NULL || s_result_queue == NULL) {
        ESP_LOGE(TAG, "failed to create pipeline queues");
        return;
    }

    if (xTaskCreate(producer_task, "producer", 3072, NULL, 5,
                    &s_producer_task) != pdPASS) {
        ESP_LOGE(TAG, "failed to create producer task");
        return;
    }
    if (xTaskCreate(processor_task, "processor", 3072, NULL, 4,
                    &s_processor_task) != pdPASS) {
        ESP_LOGE(TAG, "failed to create processor task");
        vTaskDelete(s_producer_task);
        return;
    }
    if (xTaskCreate(logger_task, "logger", 3584, NULL, 3,
                    &s_logger_task) != pdPASS) {
        ESP_LOGE(TAG, "failed to create logger task");
        vTaskDelete(s_processor_task);
        vTaskDelete(s_producer_task);
        return;
    }

    ESP_LOGI(TAG, "pipeline started: period=%d ms, queue_length=%d",
             CONFIG_PIPELINE_SAMPLE_PERIOD_MS,
             CONFIG_PIPELINE_QUEUE_LENGTH);
}
