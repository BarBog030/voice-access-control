#pragma once
#include "esp_err.h"

typedef enum {
    DISPLAY_STARTING, DISPLAY_READY, DISPLAY_PREPARING, DISPLAY_RECORDING,
    DISPLAY_FINALIZING, DISPLAY_UPLOADING, DISPLAY_ACCEPTED, DISPLAY_REJECTED,
    DISPLAY_SAVED, DISPLAY_ERROR,
} display_state_t;

/** Initialize/draw startup from app_main before recorder_task is created. */
esp_err_t display_init(void);
/** After init the sole caller is recorder_task. Transfers complete before return.
 * Basic Latin font; Polish letters are transliterated, other glyphs show '?'. */
void display_show(display_state_t state, const char *detail);
