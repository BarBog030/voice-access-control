#include "audio_capture.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>

#include "audio_pipeline_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pcm16.h"
#include "wav_header.h"

_Static_assert(pdMS_TO_TICKS(AUDIO_QUEUE_SEND_TIMEOUT_MS) > 0,
               "Queue send timeout must be at least one RTOS tick");

static const char *TAG = "audio_capture";
static TaskHandle_t capture_task_handle;
static QueueHandle_t capture_queue;
static audio_capture_config_t audio_config;
/* Cancellation is the only control flag shared across the two tasks. */
static atomic_bool cancel_requested = false;

static esp_err_t validate_audio_config(const audio_capture_config_t *config)
{
    if (config == NULL || config->sample_rate_hz != 16000 ||
        config->channels != 1 || config->block_samples == 0 ||
        config->block_samples > AUDIO_BLOCK_CAPACITY ||
        config->target_samples == 0 || config->pcm_gain == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    return ESP_OK;
}

static void generate_audio_block(int16_t *samples, uint32_t count,
                                 uint32_t first_sample, uint8_t gain)
{
    for (uint32_t i = 0; i < count; ++i) {
        /* A 64-sample sawtooth period represents 250 Hz at 16 kHz. */
        const int32_t phase = (int32_t)((first_sample + i) % 64);
        /* At gain 1 this produces PCM values (phase - 32) * 256. */
        const int32_t microphone_sample = (phase - 32) * 65536;
        /* Pack a bounded signed 24-bit value into the high bits of a slot.
         * Multiplication avoids a left shift of a negative signed value. */
        const int32_t slot = microphone_sample * 256;
        samples[i] = pcm16_from_i2s_slot(slot, gain);
    }
}

static void audio_capture_task(void *arg)
{
    const audio_capture_config_t *config = arg;
    audio_message_t message = {0};
    const TickType_t send_timeout = pdMS_TO_TICKS(AUDIO_QUEUE_SEND_TIMEOUT_MS);

    while (1) {
        ESP_LOGI(TAG, "Waiting for a recording request");
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

        uint32_t generated_samples = 0;
        uint32_t generated_blocks = 0;
        esp_err_t result = ESP_OK;
        message.type = AUDIO_MESSAGE_DATA;
        message.error = 0;

        ESP_LOGI(TAG, "Starting synthetic audio capture");
        while (generated_samples < config->target_samples) {
            if (atomic_load(&cancel_requested)) {
                result = ESP_FAIL;
                break;
            }
            const uint32_t remaining = config->target_samples - generated_samples;
            const uint32_t count = remaining < config->block_samples
                                       ? remaining
                                       : config->block_samples;

            message.block.sample_count = count;
            generate_audio_block(message.block.samples, count, generated_samples,
                                 config->pcm_gain);

            /* Copy the whole structure, waiting a bounded number of ticks.
             * Never drop a block and continue a recording with missing audio. */
            if (xQueueSend(capture_queue, &message, send_timeout) != pdPASS) {
                result = ESP_ERR_TIMEOUT;
                ESP_LOGE(TAG, "Audio queue timeout after %u ms; capture stopped "
                             "at %" PRIu32 " samples, %" PRIu32 " blocks",
                         (unsigned)AUDIO_QUEUE_SEND_TIMEOUT_MS,
                         generated_samples, generated_blocks);
                break;
            }

            generated_samples += count;
            ++generated_blocks;
        }

        if (result == ESP_OK && atomic_load(&cancel_requested)) {
            result = ESP_FAIL;
        }
        /* Stop/release the real microphone here when it is implemented.
         * No source work or shared flag reset may follow the terminal send:
         * recorder can accept a new request as soon as it consumes this item. */
        message.type = result == ESP_OK ? AUDIO_MESSAGE_END : AUDIO_MESSAGE_ERROR;
        message.error = result;
        message.block.sample_count = 0;
        ESP_LOGI(TAG, "Capture stopped: %" PRIu32 " samples, %" PRIu32
                     " blocks, result=%s",
                 generated_samples, generated_blocks, esp_err_to_name(result));

        /* Terminal delivery must not fail just because the data queue is full.
         * Recorder always drains, including after its own error/cancellation,
         * and never waits for the source before making room in the queue. */
        if (xQueueSend(capture_queue, &message, portMAX_DELAY) != pdPASS) {
            ESP_LOGE(TAG, "Terminal audio message could not be delivered");
            abort();
        }
    }
}

esp_err_t audio_capture_init(const audio_capture_config_t *config,
                             QueueHandle_t output_queue)
{
    if (capture_task_handle != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    if (output_queue == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const esp_err_t err = validate_audio_config(config);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t header[WAV_HEADER_SIZE];
    if (!wav_header_build(header, sizeof(header), config->sample_rate_hz,
                          config->target_samples)) {
        return ESP_ERR_INVALID_ARG;
    }

    audio_config = *config;
    capture_queue = output_queue;

    const size_t block_bytes = audio_config.block_samples * sizeof(int16_t);
    const size_t recording_bytes = audio_config.target_samples * sizeof(int16_t);

    ESP_LOGI(TAG, "Audio: %" PRIu32 " Hz, %" PRIu32 " channel, PCM16",
             audio_config.sample_rate_hz, audio_config.channels);
    ESP_LOGI(TAG, "PCM gain: %ux", (unsigned)audio_config.pcm_gain);
    ESP_LOGI(TAG, "Block: %" PRIu32 " samples, %zu bytes",
             audio_config.block_samples, block_bytes);
    ESP_LOGI(TAG, "Recording target: %" PRIu32 " samples, %zu bytes of PCM",
             audio_config.target_samples, recording_bytes);
    ESP_LOGI(TAG, "Prepared WAV header: %zu bytes", sizeof(header));

    const BaseType_t created = xTaskCreate(
        audio_capture_task,
        "audio_capture",
        AUDIO_CAPTURE_STACK_BYTES,
        (void *)&audio_config,
        AUDIO_CAPTURE_PRIORITY,
        &capture_task_handle);

    if (created != pdPASS) {
        capture_task_handle = NULL;
        capture_queue = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t audio_capture_request(void)
{
    if (capture_task_handle == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    atomic_store(&cancel_requested, false);
    xTaskNotifyGive(capture_task_handle);
    return ESP_OK;
}

void audio_capture_cancel(void)
{
    atomic_store(&cancel_requested, true);
}
