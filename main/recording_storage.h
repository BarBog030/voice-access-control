#pragma once

#include "esp_err.h"
#include <stddef.h>

#define RECORDING_PATH "/spiffs/recording.wav"

/** Mount the audio partition. Formatting requires an explicit Kconfig option. */
esp_err_t recording_storage_init(void);
/** Remove abandoned temporary data, check capacity and reclaim pages before RX. */
esp_err_t recording_storage_prepare(size_t wav_bytes);
