#pragma once

#include "audio_block.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

typedef struct {
    uint32_t sample_rate_hz;
    uint32_t channels;
    uint32_t block_samples;
    uint32_t target_samples;
    uint8_t pcm_gain;
} audio_capture_config_t;

/** Create the capture task and copy its configuration. Call once at startup.
 *  output_queue must store audio_block_t items and remain valid for the task's
 *  lifetime. The caller owns the queue; capture only sends to it. */
esp_err_t audio_capture_init(const audio_capture_config_t *config,
                             QueueHandle_t output_queue);

/** Signal a session after initialization. Call from task context; does not wait
 *  for completion. Notifications are not a queue of recording jobs.
 *  A latched runtime failure rejects subsequent requests until restart. */
esp_err_t audio_capture_request(void);

/** Read the latched runtime error safely across tasks/cores. ESP_OK means no
 *  runtime failure recorded; it does not mean the session has completed.
 *  Initialization failures are returned separately by audio_capture_init(). */
esp_err_t audio_capture_get_error(void);
