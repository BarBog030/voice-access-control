#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

/** Sole owner: audio_capture_task. Stop before publishing END or ERROR. */
esp_err_t microphone_start(uint32_t sample_rate_hz);
esp_err_t microphone_read(int32_t *slots, size_t capacity, size_t *count);
/** Disable RX, check the overflow latch, and release the channel and DMA. */
esp_err_t microphone_stop(void);
