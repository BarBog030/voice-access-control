#include "recorder.h"

#include <inttypes.h>
#include <stdlib.h>

#include "audio_capture.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

enum {
    AUDIO_QUEUE_LENGTH = 4,
    RECORDER_STACK_BYTES = 8192,
    RECORDER_PRIORITY = 2,
};

static const char *TAG = "recorder";
static QueueHandle_t audio_queue;
static TaskHandle_t recorder_task_handle;

static const audio_capture_config_t recording_config = {
    .sample_rate_hz = 16000,
    .channels = 1,
    .block_samples = AUDIO_BLOCK_CAPACITY,
    .target_samples = 80000,
    .pcm_gain = 1,
};

static void recorder_task(void *arg)
{
    const audio_capture_config_t *config = arg;
    audio_block_t block;
    uint32_t received_samples = 0;
    uint32_t received_blocks = 0;
    int64_t sample_sum = 0;

    while (1) {
        
        if (xQueueReceive(audio_queue, &block, portMAX_DELAY) != pdTRUE) {
            ESP_LOGE(TAG, "Could not receive an audio block");
            abort();
        }

        const uint32_t remaining = config->target_samples - received_samples;
        if (block.sample_count == 0 ||
            block.sample_count > config->block_samples ||
            block.sample_count > AUDIO_BLOCK_CAPACITY ||
            block.sample_count > remaining) {
            /* A broken internal contract is fatal at this diagnostic stage.
             * Session cancellation and recovery will follow in stages 7-8. */
            ESP_LOGE(TAG, "Invalid audio block: %" PRIu32 " samples",
                     block.sample_count);
            abort();
        }

        for (uint32_t i = 0; i < block.sample_count; ++i) {
            sample_sum += block.samples[i];
        }
        received_samples += block.sample_count;
        ++received_blocks;

        /* This stage receives a fixed sample count. An empty queue alone
         * never marks the end of a recording. An explicit END comes later. */
        if (received_samples == config->target_samples) {
            ESP_LOGI(TAG, "Recorder received: %" PRIu32 " samples, %" PRIu32
                         " blocks, sample sum=%" PRId64,
                     received_samples, received_blocks, sample_sum);
            received_samples = 0;
            received_blocks = 0;
            sample_sum = 0;
        }
    }
}

esp_err_t recorder_init(void)
{
    if (recorder_task_handle != NULL || audio_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    audio_queue = xQueueCreate(AUDIO_QUEUE_LENGTH, sizeof(audio_block_t));
    if (audio_queue == NULL) {
        return ESP_ERR_NO_MEM;
    }

    const BaseType_t created = xTaskCreate(
        recorder_task,
        "recorder",
        RECORDER_STACK_BYTES,
        (void *)&recording_config,
        RECORDER_PRIORITY,
        &recorder_task_handle);
    if (created != pdPASS) {
        recorder_task_handle = NULL;
        vQueueDelete(audio_queue);
        audio_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

    /* No producer sends data until app_main requests capture after init.
     * On failure the receiver has no work or resources of its own to release. */
    const esp_err_t err = audio_capture_init(&recording_config, audio_queue);
    if (err != ESP_OK) {
        vTaskDelete(recorder_task_handle);
        recorder_task_handle = NULL;
        vQueueDelete(audio_queue);
        audio_queue = NULL;
        return err;
    }

    ESP_LOGI(TAG, "Audio queue: %u items, %zu bytes per item",
             AUDIO_QUEUE_LENGTH, sizeof(audio_block_t));
    return ESP_OK;
}
