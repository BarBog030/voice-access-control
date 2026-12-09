#pragma once

#include "audio_message.h"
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
 *  output_queue must store audio_message_t items and remain valid for the task's
 *  lifetime. The caller owns the queue; capture only sends to it. */
esp_err_t audio_capture_init(const audio_capture_config_t *config,
                             QueueHandle_t output_queue);

/** Signal a session after initialization. Sole caller: recorder_task, only
 *  after receiving the preceding END/ERROR. Does not wait for completion. */
esp_err_t audio_capture_request(void);

/** Ask the active source to stop. Recorder must keep draining the queue until
 *  END/ERROR arrives; cancellation does not wait for the source to stop. */
void audio_capture_cancel(void);
