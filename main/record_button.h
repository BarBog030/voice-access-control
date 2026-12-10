#pragma once

#include "esp_err.h"

/** Initialize the onboard active-low GPIO35 button after recorder_init(). */
esp_err_t record_button_init(void);
