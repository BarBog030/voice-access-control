#pragma once

#include <stdint.h>

enum {
    AUDIO_BLOCK_CAPACITY = 1024,
};

/** Queue item copied by value, including the samples array.
 *  Only samples[0..sample_count-1] contain valid audio. */
typedef struct {
    uint32_t sample_count;
    int16_t samples[AUDIO_BLOCK_CAPACITY];
} audio_block_t;
