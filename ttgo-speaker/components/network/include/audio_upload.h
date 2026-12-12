#pragma once

#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

enum { UPLOAD_RESPONSE_LIMIT = 4096 };
typedef struct {
    int status_code;
    size_t body_length;
    char body[UPLOAD_RESPONSE_LIMIT + 1];
} upload_response_t;

/** Payload progress, called synchronously by the uploading task. No ownership
 * of PCM or network buffers is transferred; callback should return quickly. */
typedef void (*audio_upload_progress_cb_t)(uint32_t sent, uint32_t total, void *context);

/** Stream a closed WAV as multipart field 'file'. Caller owns response storage.
 * One caller (recorder_task), no worker task and no whole-file allocation. */
esp_err_t audio_upload(const char *url, const char *path, upload_response_t *response,
                        audio_upload_progress_cb_t progress, void *context);
