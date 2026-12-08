#pragma once

#include "esp_err.h"

/** Create the PCM queue, its receiver task, and the capture task.
 *  Call once at startup; recording is requested separately in this stage. */
esp_err_t recorder_init(void);
