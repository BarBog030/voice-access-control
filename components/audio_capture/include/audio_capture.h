#pragma once

#include "esp_err.h"

/** Create the capture task. Call once during application startup. */
esp_err_t audio_capture_init(void);

/** Signal a session after initialization. Call from task context; does not wait
 *  for completion. Notifications are not a queue of recording jobs. */
esp_err_t audio_capture_request(void);
