#include "audio_capture.h"

#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdlib.h>
#include <math.h>

#include "audio_pipeline_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pcm16.h"
#include "wav_header.h"
#include "esp_timer.h"
#include "microphone.h"
#include "sdkconfig.h"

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

typedef struct {
    uint64_t sum_squares;
    int64_t sum;
    uint32_t samples;
    uint32_t peak;
    uint32_t clipped;
} audio_statistics_t;

static int16_t convert_sample(int32_t slot, uint8_t gain, audio_statistics_t *statistics)
{
    bool clipped = false;
    const int16_t pcm = pcm16_from_i2s_slot_with_clipping(slot, gain, &clipped);
    const int32_t value = pcm;
    const uint32_t magnitude = value < 0 ? (uint32_t)-value : (uint32_t)value;
    if (magnitude > statistics->peak) statistics->peak = magnitude;
    statistics->sum_squares += (uint64_t)((int64_t)value * value);
    statistics->sum += value;
    ++statistics->samples;
    statistics->clipped += clipped;
    return pcm;
}

#if CONFIG_TTGO_AUDIO_GENERATOR
static void generate_audio_block(int16_t *samples, uint32_t count,
                                 uint32_t first_sample, uint8_t gain,
                                 audio_statistics_t *statistics)
{
    for (uint32_t i = 0; i < count; ++i) {
        /* A 64-sample sawtooth period represents 250 Hz at 16 kHz. */
        const int32_t phase = (int32_t)((first_sample + i) % 64);
        /* At gain 1 this produces PCM values (phase - 32) * 256. */
        const int32_t microphone_sample = (phase - 32) * 65536;
        /* Pack a bounded signed 24-bit value into the high bits of a slot.
         * Multiplication avoids a left shift of a negative signed value. */
        const int32_t slot = microphone_sample * 256;
        samples[i] = convert_sample(slot, gain, statistics);
    }
}
#else
static esp_err_t read_microphone_samples(int16_t *samples, uint32_t count, uint8_t gain,
                                         audio_statistics_t *statistics, int64_t deadline)
{
    int32_t slots[256];
    for (uint32_t offset = 0; offset < count;) {
        if (atomic_load(&cancel_requested)) return ESP_FAIL;
        if (esp_timer_get_time() >= deadline) return ESP_ERR_TIMEOUT;
        const uint32_t remaining = count - offset;
        size_t received = 0;
        const esp_err_t err = microphone_read(slots, remaining < 256 ? remaining : 256,
                                              &received);
        if (err != ESP_OK) return err;
        if (samples != NULL) {
            for (size_t i = 0; i < received; ++i) {
                samples[offset + i] = convert_sample(slots[i], gain, statistics);
            }
        }
        offset += received;
    }
    return ESP_OK;
}
#endif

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
        audio_statistics_t statistics = {0};
        const int64_t started = esp_timer_get_time();
        const int64_t deadline = started + 8000000;

#if CONFIG_TTGO_AUDIO_GENERATOR
        TickType_t pacing_tick = xTaskGetTickCount();
        TickType_t previous_target_tick = 0;
        ESP_LOGI(TAG, "Starting synthetic audio capture");
#else
        ESP_LOGI(TAG, "Starting INMP441 capture; discarding 4096 startup samples");
        result = microphone_start(config->sample_rate_hz);
        if (result == ESP_OK) {
            result = read_microphone_samples(NULL, 4096, config->pcm_gain, NULL, deadline);
        }
#endif
        while (result == ESP_OK && generated_samples < config->target_samples) {
            if (atomic_load(&cancel_requested)) {
                result = ESP_FAIL;
                break;
            }
            if (esp_timer_get_time() >= deadline) {
                result = ESP_ERR_TIMEOUT;
                break;
            }
            const uint32_t remaining = config->target_samples - generated_samples;
            const uint32_t count = remaining < config->block_samples
                                       ? remaining
                                       : config->block_samples;

            message.block.sample_count = count;
#if CONFIG_TTGO_AUDIO_GENERATOR
            generate_audio_block(message.block.samples, count, generated_samples,
                                 config->pcm_gain, &statistics);
#else
            result = read_microphone_samples(message.block.samples, count, config->pcm_gain,
                                             &statistics, deadline);
            if (result != ESP_OK) break;
#endif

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
#if CONFIG_TTGO_AUDIO_GENERATOR
            /* Match the sensor's average data rate. Cumulative rounding avoids
             * turning every 64 ms block into 60 ms at a 100 Hz RTOS tick. */
            const TickType_t target_tick = (TickType_t)(
                ((uint64_t)generated_samples * configTICK_RATE_HZ + config->sample_rate_hz - 1) /
                config->sample_rate_hz);
            if (target_tick > previous_target_tick) {
                xTaskDelayUntil(&pacing_tick, target_tick - previous_target_tick);
                previous_target_tick = target_tick;
            }
#endif
        }

        if (result == ESP_OK && atomic_load(&cancel_requested)) {
            result = ESP_FAIL;
        }
#if CONFIG_TTGO_AUDIO_MICROPHONE
        const esp_err_t stop_error = microphone_stop();
        if (result == ESP_OK) result = stop_error;
#endif
        if (statistics.samples != 0) {
            ESP_LOGI(TAG, "Signal: processed=%" PRIu32 " peak=%" PRIu32
                         " RMS=%.1f mean=%.1f clipped=%" PRIu32 "; elapsed=%" PRId64 " ms",
                     statistics.samples, statistics.peak,
                     sqrt((double)statistics.sum_squares / statistics.samples),
                     (double)statistics.sum / statistics.samples, statistics.clipped,
                     (esp_timer_get_time() - started) / 1000);
        }
        /* No source work or shared flag reset may follow the terminal send. */
        message.type = result == ESP_OK ? AUDIO_MESSAGE_END : AUDIO_MESSAGE_ERROR;
        message.error = result;
        message.block.sample_count = 0;
        ESP_LOGI(TAG, "Capture stopped: %" PRIu32 " samples, %" PRIu32
                     " blocks, result=%s",
                 generated_samples, generated_blocks, esp_err_to_name(result));
        ESP_LOGI(TAG, "Capture stack free: %u B", (unsigned)uxTaskGetStackHighWaterMark(NULL));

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
