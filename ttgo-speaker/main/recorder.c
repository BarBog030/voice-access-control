#include "recorder.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>

#include "audio_capture.h"
#include "audio_pipeline_config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "recorder_session.h"
#include "recording_file.h"
#include "recording_storage.h"
#include "sdkconfig.h"
#include "audio_upload.h"
#include "wifi_connection.h"
#include "esp_heap_caps.h"
#include "identification_result.h"
#include "display.h"
#include "esp_timer.h"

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
#include "storage_self_test.h"

typedef enum {
    DIAGNOSTIC_NONE,
    DIAGNOSTIC_BUSY,
    DIAGNOSTIC_QUEUE_TIMEOUT,
    DIAGNOSTIC_INVALID_DATA,
    DIAGNOSTIC_NORMAL,
    DIAGNOSTIC_STORAGE_FULL,
} diagnostic_case_t;

typedef struct {
    recorder_error_t error;
    int32_t capture_error;
    uint32_t received_samples;
} diagnostic_result_t;

static QueueHandle_t diagnostic_results;
enum { DIAGNOSTIC_PAUSE_MS = 200, DIAGNOSTIC_QUEUE_PAUSE_MS = 1000,
       DIAGNOSTIC_RESULT_TIMEOUT_MS = 45000 };
_Static_assert((unsigned)DIAGNOSTIC_PAUSE_MS > (unsigned)AUDIO_QUEUE_SEND_TIMEOUT_MS,
               "Diagnostic receiver pause must outlast the DATA timeout");
#endif

static const audio_capture_config_t recording_config = {
    .sample_rate_hz = 16000,
    .channels = 1,
    .block_samples = AUDIO_BLOCK_CAPACITY,
    .target_samples = 80000,
    .pcm_gain = CONFIG_TTGO_PCM_GAIN,
};

static void upload_progress(uint32_t sent, uint32_t total, void *context)
{
    (void)context;
    display_upload_progress(sent, total);
}

static esp_err_t upload_recording(upload_response_t *response)
{
    /* A Wi-Fi wait can fail before audio_upload clears a previous reply. */
    *response = (upload_response_t){0};
    esp_err_t upload_error = wifi_connection_wait(15000);
    if (upload_error != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi unavailable: %s", esp_err_to_name(upload_error));
        display_show(DISPLAY_ERROR, "WIFI NOT CONNECTED");
        return upload_error;
    }
    upload_error = audio_upload(CONFIG_TTGO_API_URL, RECORDING_PATH, response,
                                 upload_progress, NULL);
    ESP_LOGI(TAG, "HTTP status=%d, response=%.*s", response->status_code,
             (int)response->body_length, response->body);
    if (upload_error != ESP_OK) {
        ESP_LOGE(TAG, "Upload failed: %s", esp_err_to_name(upload_error));
        if (response->status_code == 400 &&
            identification_error_is_short_speech(response->body, response->body_length)) {
            ESP_LOGW(TAG, "Not enough speech after VAD; server produced no score");
            display_show(DISPLAY_SPEECH_REQUIRED, "");
        } else if (response->status_code >= 300) {
            char detail[32];
            snprintf(detail, sizeof(detail), "SERVER HTTP %d", response->status_code);
            display_show(DISPLAY_ERROR, detail);
        } else if (response->status_code >= 200) {
            display_show(DISPLAY_ERROR, upload_error == ESP_ERR_INVALID_SIZE ?
                         "REPLY TOO LARGE" : "INCOMPLETE RESPONSE");
        } else {
            display_show(DISPLAY_ERROR, upload_error == ESP_ERR_TIMEOUT ?
                         "SERVER TIMEOUT" : "SERVER UNREACHABLE");
        }
    } else {
        identification_result_t result;
        if (!identification_result_parse(response->body, response->body_length, &result)) {
            upload_error = ESP_ERR_INVALID_RESPONSE;
            ESP_LOGE(TAG, "Invalid identification response");
            display_show(DISPLAY_ERROR, "SERVER RESPONSE");
        } else {
            if (result.has_score) ESP_LOGI(TAG, "Best match score=%.4f", result.score);
            else ESP_LOGI(TAG, "Best match score unavailable");
            if (result.authenticated) {
                ESP_LOGI(TAG, "Authenticated: %s", result.matched_user);
                display_show_result(DISPLAY_ACCEPTED, result.matched_user, result.has_score, result.score);
            } else {
                ESP_LOGI(TAG, "Speaker rejected");
                display_show_result(DISPLAY_REJECTED, "TRY AGAIN", result.has_score, result.score);
            }
        }
    }
    return upload_error;
}

static void recorder_task(void *arg)
{
    const audio_capture_config_t *config = arg;
    audio_message_t message;
    recorder_session_t session = {0};
    recording_file_t file = {0};
    static upload_response_t response; /* Sole owner: recorder_task; not on its stack. */
    uint32_t completed_sessions = 0;
    uint32_t recording_failures = 0, upload_failures = 0;

    while (1) {
        display_show(DISPLAY_READY, "PRESS BUTTON");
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
        display_show(DISPLAY_PREPARING, "");
        const int64_t preparing_started = esp_timer_get_time();
        if (recording_storage_prepare(44 + (size_t)config->target_samples * 2) != ESP_OK ||
            !recording_file_open(&file, RECORDING_PATH, config->sample_rate_hz,
                                  config->target_samples)) {
            ESP_LOGE(TAG, "Could not open recording file");
            session.error = RECORDER_ERROR_STORAGE;
            session.state = RECORDER_FINALIZING;
            goto finalize;
        }
        ESP_LOGI(TAG, "Storage prepare/open: %" PRId64 " us",
                 esp_timer_get_time() - preparing_started);
#if CONFIG_TTGO_RECORDER_SELF_TEST
        if (diagnostic == DIAGNOSTIC_BUSY) {
            vTaskDelay(pdMS_TO_TICKS(DIAGNOSTIC_PAUSE_MS));
        }
#endif
        display_recording_progress(NULL, 0, 0, config->target_samples);
        const esp_err_t err = audio_capture_request();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Capture start failed: %s", esp_err_to_name(err));
            session.error = RECORDER_ERROR_CAPTURE;
            session.capture_error = err;
            session.state = RECORDER_FINALIZING;
            goto finalize;
        }

#if CONFIG_TTGO_RECORDER_SELF_TEST
        if (diagnostic == DIAGNOSTIC_QUEUE_TIMEOUT) {
            vTaskDelay(pdMS_TO_TICKS(DIAGNOSTIC_QUEUE_PAUSE_MS));
        }
        bool inject_invalid_data = diagnostic == DIAGNOSTIC_INVALID_DATA;
#endif
        recorder_action_t action;
        TickType_t maximum_write_ticks = 0;
        UBaseType_t maximum_queue_depth = 0;
        do {
            const UBaseType_t depth = uxQueueMessagesWaiting(audio_queue);
            if (depth > maximum_queue_depth) maximum_queue_depth = depth;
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
            if (message.type == AUDIO_MESSAGE_DATA && session.state == RECORDER_RECORDING) {
                const TickType_t before = xTaskGetTickCount();
                const bool written = recording_file_write(&file, message.block.samples,
                                                           message.block.sample_count);
                const TickType_t elapsed = xTaskGetTickCount() - before;
                if (elapsed > maximum_write_ticks) maximum_write_ticks = elapsed;
                if (!written) {
                    action = recorder_session_fail(&session, RECORDER_ERROR_STORAGE);
                } else {
                    display_recording_progress(message.block.samples, message.block.sample_count,
                                                session.received_samples, config->target_samples);
                }
            }
            if (action == RECORDER_CANCEL_CAPTURE) {
                ESP_LOGW(TAG, "Session: RECORDING -> DRAINING, error=%d",
                         (int)session.error);
                audio_capture_cancel();
            }
        } while (action != RECORDER_FINISHED);
        ESP_LOGI(TAG, "Storage: max block write=%lu ms, observed queue=%u/%u",
                 (unsigned long)(maximum_write_ticks * portTICK_PERIOD_MS),
                 (unsigned)maximum_queue_depth, (unsigned)AUDIO_QUEUE_LENGTH);

finalize:
        /* Source is stopped (or was never started). Keep admission closed
         * through file finalization and, later, upload. */
        ESP_LOGI(TAG, "Session: FINALIZING");
        display_show(DISPLAY_FINALIZING, "");
        if (session.error == RECORDER_ERROR_NONE) {
            if (!recording_file_finish(&file)) {
                session.error = RECORDER_ERROR_STORAGE;
            } else {
                ESP_LOGI(TAG, "WAV closed: %s, %" PRIu32 " bytes",
                         RECORDING_PATH, 44 + config->target_samples * 2);
#if CONFIG_TTGO_AUDIO_GENERATOR
                if (!recording_file_verify_generator(RECORDING_PATH, config->sample_rate_hz,
                                                     config->target_samples, config->pcm_gain)) {
                    ESP_LOGE(TAG, "WAV readback failed");
                    session.error = RECORDER_ERROR_STORAGE;
                } else {
                    ESP_LOGI(TAG, "WAV READBACK PASS: header, all PCM samples and EOF");
                }
#endif
            }
        }
        if (session.error != RECORDER_ERROR_NONE) {
            recording_file_abort(&file);
        }
        if (session.error == RECORDER_ERROR_NONE) {
            ESP_LOGI(TAG, "Recording complete: %" PRIu32 " samples, %" PRIu32
                         " blocks, sample sum=%" PRId64,
                     session.received_samples, session.received_blocks,
                     session.sample_sum);
            if (CONFIG_TTGO_API_URL[0] != '\0') {
#if CONFIG_TTGO_RECORDER_SELF_TEST
                if (diagnostic == DIAGNOSTIC_NONE)
#endif
                {
                    ESP_LOGI(TAG, "Phase: UPLOADING (recording admission remains closed)");
                    display_show(DISPLAY_UPLOADING, "");
                    if (upload_recording(&response) != ESP_OK) ++upload_failures;
                    vTaskDelay(pdMS_TO_TICKS(CONFIG_TTGO_RESULT_HOLD_MS));
                }
            } else {
                display_show(DISPLAY_SAVED, "SAVED LOCALLY");
                vTaskDelay(pdMS_TO_TICKS(CONFIG_TTGO_RESULT_HOLD_MS));
            }
        } else {
            ++recording_failures;
            display_show(DISPLAY_ERROR, "RECORDING FAILED");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_TTGO_RESULT_HOLD_MS));
            ESP_LOGE(TAG, "Recording rejected: error=%d, capture=%" PRId32
                         ", received=%" PRIu32 " samples",
                     (int)session.error, session.capture_error,
                     session.received_samples);
        }
        if (!recorder_session_finish(&session)) {
            abort();
        }
        ESP_LOGI(TAG, "Session: FINALIZING -> IDLE");
        ++completed_sessions;
        ESP_LOGI(TAG, "Diagnostics: sessions=%" PRIu32 " record_errors=%" PRIu32
                     " upload_errors=%" PRIu32 " heap=%zu minimum=%zu recorder_stack_free=%u B",
                 completed_sessions, recording_failures, upload_failures, heap_caps_get_free_size(MALLOC_CAP_8BIT),
                 heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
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

esp_err_t recorder_wait_idle(uint32_t timeout_ms)
{
    const TickType_t started = xTaskGetTickCount();
    while (!atomic_load(&request_available)) {
        if (xTaskGetTickCount() - started >= pdMS_TO_TICKS(timeout_ms)) return ESP_ERR_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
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
        ((diagnostic == DIAGNOSTIC_INVALID_DATA || diagnostic == DIAGNOSTIC_STORAGE_FULL) &&
         result.received_samples != 0)) {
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
    /* A reset in the capacity test may have left its diagnostic file behind. */
    const esp_err_t cleanup_error = storage_self_test_cleanup();
    if (cleanup_error != ESP_OK) return cleanup_error;
    static const struct {
        diagnostic_case_t diagnostic;
        recorder_error_t expected_error;
    } cases[] = {
        {DIAGNOSTIC_BUSY, RECORDER_ERROR_NONE},
        {DIAGNOSTIC_QUEUE_TIMEOUT, RECORDER_ERROR_CAPTURE},
        {DIAGNOSTIC_NORMAL, RECORDER_ERROR_NONE},
        {DIAGNOSTIC_INVALID_DATA, RECORDER_ERROR_INVALID_BLOCK},
        {DIAGNOSTIC_NORMAL, RECORDER_ERROR_NONE},
        {DIAGNOSTIC_STORAGE_FULL, RECORDER_ERROR_STORAGE},
        {DIAGNOSTIC_NORMAL, RECORDER_ERROR_NONE},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        if (cases[i].diagnostic == DIAGNOSTIC_STORAGE_FULL) {
            const esp_err_t fill_error = storage_self_test_fill();
            if (fill_error != ESP_OK) return fill_error;
        }
        const esp_err_t err = run_self_test_case(cases[i].diagnostic,
                                                cases[i].expected_error);
        if (cases[i].diagnostic == DIAGNOSTIC_STORAGE_FULL) {
            const esp_err_t cleanup_error = storage_self_test_cleanup();
            if (cleanup_error != ESP_OK) return cleanup_error;
            if (err != ESP_OK) return err;
            if (!recording_file_verify_generator(RECORDING_PATH,
                    recording_config.sample_rate_hz, recording_config.target_samples,
                    recording_config.pcm_gain)) return ESP_FAIL;
            ESP_LOGI(TAG, "STORAGE SELF-TEST PASS: capacity rejection preserved previous WAV");
        }
        if (err != ESP_OK) {
            return err;
        }
    }
    ESP_LOGI(TAG, "SELF-TEST: 7/7 sessions passed; enabling button next");
    return ESP_OK;
#else
    return ESP_ERR_NOT_SUPPORTED;
#endif
}
