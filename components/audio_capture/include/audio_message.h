#pragma once

#include "audio_block.h"

typedef enum {
    AUDIO_MESSAGE_DATA,
    AUDIO_MESSAGE_END,
    AUDIO_MESSAGE_ERROR,
} audio_message_type_t;

/** Fixed-size queue item copied by value.
 *  DATA: error == 0, block contains valid PCM samples.
 *  END: error == 0, sample_count == 0, source has stopped successfully.
 *  ERROR: error != 0, sample_count == 0, source has stopped with failure.
 *  Firmware uses ESP-IDF error codes in the int32_t field. Keeping this
 *  representation independent of the SDK allows host-side protocol tests. */
typedef struct {
    audio_message_type_t type;
    int32_t error;
    audio_block_t block;
} audio_message_t;
