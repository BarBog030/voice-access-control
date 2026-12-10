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
#include "sdkconfig.h"

_Static_assert(AUDIO_QUEUE_LENGTH > 0, "Audio queue must hold at least one block");
_Static_assert(ATOMIC_BOOL_LOCK_FREE == 2,
               "ISR admission requires always lock-free bool atomics");

static const char *TAG = "recorder";
static QueueHandle_t audio_queue;
static TaskHandle_t recorder_task_handle;
/* Admission only: false before initialization and while a request is in flight.
 * Session state/counters are owned exclusively by recorder_task. */
static atomic_bool request_available = false;

#if CONFIG_TTGO_RECORDER_SELF_TEST
typedef enum {
    DIAGNOSTIC_NONE,
    DIAGNOSTIC_BUSY,
    DIAGNOSTIC_QUEUE_TIMEOUT,
    DIAGNOSTIC_INVALID_DATA,
    DIAGNOSTIC_NORMAL,
} diagnostic_case_t;

typedef struct {
    recorder_error_t error;
    int32_t capture_error;
    uint32_t received_samples;
} diagnostic_result_t;

static QueueHandle_t diagnostic_results;
enum { DIAGNOSTIC_PAUSE_MS = 200, DIAGNOSTIC_RESULT_TIMEOUT_MS = 2000 };
_Static_assert((unsigned)DIAGNOSTIC_PAUSE_MS > (unsigned)AUDIO_QUEUE_SEND_TIMEOUT_MS,
               "Diagnostic receiver pause must outlast the DATA timeout");
#endif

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
        const uint32_t request = ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
#if CONFIG_TTGO_RECORDER_SELF_TEST
        /* Regular Give notifications carry 1. Tests send an explicit value.
         * The notification transports the case, avoiding shared test settings. */
        const diagnostic_case_t diagnostic = (diagnostic_case_t)(request - 1);
#else
        (void)request;
#endif
        if (!recorder_session_begin(&session, config->target_samples,
                                     config->block_samples)) {
            ESP_LOGE(TAG, "Could not begin a recording session");
            atomic_store(&request_available, true);
            continue;
        }
        ESP_LOGI(TAG, "Session: IDLE -> RECORDING");
#if CONFIG_TTGO_RECORDER_SELF_TEST
        if (diagnostic == DIAGNOSTIC_BUSY) {
            vTaskDelay(pdMS_TO_TICKS(DIAGNOSTIC_PAUSE_MS));
        }
#endif
        const esp_err_t err = audio_capture_request();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Capture start failed: %s", esp_err_to_name(err));
            session = (recorder_session_t){0};
            atomic_store(&request_available, true);
            continue;
        }

#if CONFIG_TTGO_RECORDER_SELF_TEST
        if (diagnostic == DIAGNOSTIC_QUEUE_TIMEOUT) {
            vTaskDelay(pdMS_TO_TICKS(DIAGNOSTIC_PAUSE_MS));
        }
        bool inject_invalid_data = diagnostic == DIAGNOSTIC_INVALID_DATA;
#endif
        recorder_action_t action;
        do {
            if (xQueueReceive(audio_queue, &message, portMAX_DELAY) != pdTRUE) {
                ESP_LOGE(TAG, "Audio queue receive failed");
                abort();
            }
#if CONFIG_TTGO_RECORDER_SELF_TEST
            if (inject_invalid_data && message.type == AUDIO_MESSAGE_DATA) {
                message.block.sample_count = 0;
                inject_invalid_data = false;
            }
#endif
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
#if CONFIG_TTGO_RECORDER_SELF_TEST
        if (diagnostic != DIAGNOSTIC_NONE) {
            const diagnostic_result_t result = {
                .error = session.error,
                .capture_error = session.capture_error,
                .received_samples = session.received_samples,
            };
            if (xQueueSend(diagnostic_results, &result, 0) != pdPASS) {
                ESP_LOGE(TAG, "Diagnostic result queue is full");
            }
        }
#endif
    }
}

static void delete_queues(void)
{
    if (audio_queue != NULL) {
        vQueueDelete(audio_queue);
        audio_queue = NULL;
    }
#if CONFIG_TTGO_RECORDER_SELF_TEST
    if (diagnostic_results != NULL) {
        vQueueDelete(diagnostic_results);
        diagnostic_results = NULL;
    }
#endif
}

esp_err_t recorder_init(void)
{
    if (recorder_task_handle != NULL || audio_queue != NULL) {
        return ESP_ERR_INVALID_STATE;
    }

#if CONFIG_TTGO_RECORDER_SELF_TEST
    diagnostic_results = xQueueCreate(1, sizeof(diagnostic_result_t));
    if (diagnostic_results == NULL) {
        return ESP_ERR_NO_MEM;
    }
#endif
    audio_queue = xQueueCreate(AUDIO_QUEUE_LENGTH, sizeof(audio_message_t));
    if (audio_queue == NULL) {
        delete_queues();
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
        delete_queues();
        return ESP_ERR_NO_MEM;
    }

    /* No producer sends data until recorder_task requests capture after init.
     * On failure the receiver has no work or resources of its own to release. */
    const esp_err_t err = audio_capture_init(&recording_config, audio_queue);
    if (err != ESP_OK) {
        vTaskDelete(recorder_task_handle);
        recorder_task_handle = NULL;
        delete_queues();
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

esp_err_t recorder_request_from_isr(BaseType_t *higher_priority_task_woken)
{
    bool expected = true;
    if (!atomic_compare_exchange_strong(&request_available, &expected, false)) {
        return ESP_ERR_INVALID_STATE;
    }
    vTaskNotifyGiveFromISR(recorder_task_handle, higher_priority_task_woken);
    return ESP_OK;
}

#if CONFIG_TTGO_RECORDER_SELF_TEST
static esp_err_t run_self_test_case(diagnostic_case_t diagnostic,
                                    recorder_error_t expected_error)
{
    bool expected = true;
    if (!atomic_compare_exchange_strong(&request_available, &expected, false)) {
        return ESP_ERR_INVALID_STATE;
    }
    xTaskNotify(recorder_task_handle, (uint32_t)diagnostic + 1, eSetValueWithOverwrite);
    if (diagnostic == DIAGNOSTIC_BUSY && recorder_request() != ESP_ERR_INVALID_STATE) {
        return ESP_FAIL;
    }
    diagnostic_result_t result;
    if (xQueueReceive(diagnostic_results, &result,
                       pdMS_TO_TICKS(DIAGNOSTIC_RESULT_TIMEOUT_MS)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (result.error != expected_error ||
        (expected_error == RECORDER_ERROR_NONE &&
         result.received_samples != recording_config.target_samples) ||
        (diagnostic == DIAGNOSTIC_QUEUE_TIMEOUT &&
         result.capture_error != ESP_ERR_TIMEOUT) ||
        (diagnostic == DIAGNOSTIC_INVALID_DATA && result.received_samples != 0)) {
        ESP_LOGE(TAG, "Self-test case %d failed: error=%d capture=%" PRId32
                     " samples=%" PRIu32,
                 (int)diagnostic, (int)result.error, result.capture_error,
                 result.received_samples);
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "SELF-TEST PASS: case=%d error=%d samples=%" PRIu32,
             (int)diagnostic, (int)result.error, result.received_samples);
    return ESP_OK;
}
#endif

esp_err_t recorder_run_self_tests(void)
{
#if CONFIG_TTGO_RECORDER_SELF_TEST
    if (diagnostic_results == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    static const struct {
        diagnostic_case_t diagnostic;
        recorder_error_t expected_error;
    } cases[] = {
        {DIAGNOSTIC_BUSY, RECORDER_ERROR_NONE},
        {DIAGNOSTIC_QUEUE_TIMEOUT, RECORDER_ERROR_CAPTURE},
        {DIAGNOSTIC_NORMAL, RECORDER_ERROR_NONE},
        {DIAGNOSTIC_INVALID_DATA, RECORDER_ERROR_INVALID_BLOCK},
        {DIAGNOSTIC_NORMAL, RECORDER_ERROR_NONE},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const esp_err_t err = run_self_test_case(cases[i].diagnostic,
                                                cases[i].expected_error);
        if (err != ESP_OK) {
            return err;
        }
    }
    ESP_LOGI(TAG, "SELF-TEST: 5/5 sessions passed; enabling button next");
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
