#pragma once

#include "esp_err.h"

/** Create the audio message queue and both tasks. Call once at startup. */
esp_err_t recorder_init(void);

/** Request one session from task context. Returns ESP_ERR_INVALID_STATE before
 *  initialization or while a request/session is already in flight.
 *  Busy requests are rejected immediately, never queued for later execution. */
esp_err_t recorder_request(void);
