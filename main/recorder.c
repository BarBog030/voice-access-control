#include "recorder.h"

#include <inttypes.h>
#include <stdlib.h>
#include <stdatomic.h>

#include "audio_capture.h"
#include "audio_pipeline_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "recorder_session.h"

_Static_assert(AUDIO_QUEUE_LENGTH > 0, "Audio queue must hold at least one block");

static const char *TAG = "recorder";
static QueueHandle_t audio_queue;
static TaskHandle_t recorder_task_handle;
/* Admission only: false before initialization and while a request is in flight.
 * Session state/counters are owned exclusively by recorder_task. */
static atomic_bool request_available = false;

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
    audio_message_t message;
    recorder_session_t session = {0};

    while (1) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (!recorder_session_begin(&session, config->target_samples,
                                     config->block_samples)) {
            ESP_LOGE(TAG, "Could not begin a recording session");
            atomic_store(&request_available, true);
            continue;
        }
        ESP_LOGI(TAG, "Session: IDLE -> RECORDING");
        const esp_err_t err = audio_capture_request();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Capture start failed: %s", esp_err_to_name(err));
            session = (recorder_session_t){0};
            atomic_store(&request_available, true);
            continue;
        }

        recorder_action_t action;
        do {
            if (xQueueReceive(audio_queue, &message, portMAX_DELAY) != pdTRUE) {
                ESP_LOGE(TAG, "Audio queue receive failed");
                abort();
            }
            action = recorder_session_accept(&session, &message);
            if (action == RECORDER_CANCEL_CAPTURE) {
                ESP_LOGW(TAG, "Session: RECORDING -> DRAINING, error=%d",
                         (int)session.error);
                audio_capture_cancel();
            }
        } while (action != RECORDER_FINISHED);

        /* The terminal message confirms the source is stopped. All earlier
         * DATA has been received/discarded in FIFO order. Future WAV cleanup
         * and upload belong here, before reopening admission to new requests. */
        ESP_LOGI(TAG, "Session: FINALIZING");
        if (session.error == RECORDER_ERROR_NONE) {
            ESP_LOGI(TAG, "Recording complete: %" PRIu32 " samples, %" PRIu32
                         " blocks, sample sum=%" PRId64,
                     session.received_samples, session.received_blocks,
                     session.sample_sum);
        } else {
            ESP_LOGE(TAG, "Recording rejected: error=%d, capture=%" PRId32
                         ", received=%" PRIu32 " samples",
                     (int)session.error, session.capture_error,
                     session.received_samples);
        }
        if (!recorder_session_finish(&session)) {
            abort();
        }
        ESP_LOGI(TAG, "Session: FINALIZING -> IDLE");
        /* Do not clear task notifications here: a newly accepted request may
         * arrive immediately after this store, before the next wait. */
        atomic_store(&request_available, true);
    }
}

esp_err_t recorder_init(void)
{
    if (recorder_task_handle != NULL || audio_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    audio_queue = xQueueCreate(AUDIO_QUEUE_LENGTH, sizeof(audio_message_t));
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

    /* No producer sends data until recorder_task requests capture after init.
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
             (unsigned)AUDIO_QUEUE_LENGTH, sizeof(audio_message_t));
    const size_t queue_storage_bytes = AUDIO_QUEUE_LENGTH * sizeof(audio_message_t);
    const size_t stack_bytes = AUDIO_CAPTURE_STACK_BYTES + RECORDER_STACK_BYTES;
    ESP_LOGI(TAG, "Pipeline storage: %zu bytes queue + %zu bytes task stacks "
                 "= %zu bytes (excludes kernel/allocator overhead)",
             queue_storage_bytes, stack_bytes, queue_storage_bytes + stack_bytes);
    ESP_LOGI(TAG, "DATA send wait: %u ms; terminal messages wait for delivery",
             (unsigned)AUDIO_QUEUE_SEND_TIMEOUT_MS);
    /* Publish readiness only after the queue, both tasks and their handles
     * are initialized. Requests made earlier cannot access partial startup. */
    atomic_store(&request_available, true);
    return ESP_OK;
}

esp_err_t recorder_request(void)
{
    bool expected = true;
    if (!atomic_compare_exchange_strong(&request_available, &expected, false)) {
        return ESP_ERR_INVALID_STATE;
    }
    xTaskNotifyGive(recorder_task_handle);
    return ESP_OK;
}
