#include "recorder.h"

#include <inttypes.h>
#include <stdlib.h>

#include "audio_capture.h"
#include "audio_pipeline_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

_Static_assert(AUDIO_QUEUE_LENGTH > 0, "Audio queue must hold at least one block");
_Static_assert(pdMS_TO_TICKS(AUDIO_QUEUE_RECEIVE_TIMEOUT_MS) > 0,
               "Queue receive timeout must be at least one RTOS tick");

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

static void check_capture_error(uint32_t received_samples)
{
    const esp_err_t err = audio_capture_get_error();
    if (err == ESP_OK) {
        return;
    }

    /* A failed producer sends no further blocks. Discard its queued tail.
     * The diagnostic receiver stays stopped until restart; session recovery
     * and in-band END/ERROR messages will be introduced in stage 8. */
    xQueueReset(audio_queue);
    ESP_LOGE(TAG, "Recording rejected after %" PRIu32 " received samples: %s; "
                 "queued audio discarded, restart required",
             received_samples, esp_err_to_name(err));
    while (1) {
        vTaskSuspend(NULL);
    }
}

static void recorder_task(void *arg)
{
    const audio_capture_config_t *config = arg;
    audio_block_t block;
    uint32_t received_samples = 0;
    uint32_t received_blocks = 0;
    int64_t sample_sum = 0;
    const TickType_t receive_timeout =
        pdMS_TO_TICKS(AUDIO_QUEUE_RECEIVE_TIMEOUT_MS);

    while (1) {
        check_capture_error(received_samples);
        const BaseType_t received = xQueueReceive(audio_queue, &block,
                                                  receive_timeout);
        check_capture_error(received_samples);
        if (received != pdTRUE) {
            /* An idle timeout only gives us a chance to check capture_error.
             * It is neither a failed recording nor an end-of-stream marker. */
            continue;
        }

        const uint32_t remaining = config->target_samples - received_samples;
        if (block.sample_count == 0 ||
            block.sample_count > config->block_samples ||
            block.sample_count > AUDIO_BLOCK_CAPACITY ||
            block.sample_count > remaining) {
            /* A broken internal contract is fatal at this diagnostic stage.
             * Recovery from a malformed stream will follow in stage 8. */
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
             (unsigned)AUDIO_QUEUE_LENGTH, sizeof(audio_block_t));
    const size_t queue_storage_bytes = AUDIO_QUEUE_LENGTH * sizeof(audio_block_t);
    const size_t stack_bytes = AUDIO_CAPTURE_STACK_BYTES + RECORDER_STACK_BYTES;
    ESP_LOGI(TAG, "Pipeline storage: %zu bytes queue + %zu bytes task stacks "
                 "= %zu bytes (excludes kernel/allocator overhead)",
             queue_storage_bytes, stack_bytes, queue_storage_bytes + stack_bytes);
    ESP_LOGI(TAG, "Queue send wait: %u ms; receiver error check wait: %u ms",
             (unsigned)AUDIO_QUEUE_SEND_TIMEOUT_MS,
             (unsigned)AUDIO_QUEUE_RECEIVE_TIMEOUT_MS);
    return ESP_OK;
}
