#pragma once

#include "esp_err.h"

/* Diagnostic build only. Called before enabling the button, with recorder idle. */
esp_err_t storage_self_test_fill(void);
esp_err_t storage_self_test_cleanup(void);
