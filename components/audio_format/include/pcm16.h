#pragma once

#include <stdint.h>
#include <stdbool.h>

/** Convert one slot containing left-aligned signed 24-bit data to PCM16.
 *  Ignore the low 8 bits, multiply the decoded sample by integer gain, then
 *  divide by 256, rounding down, and saturate to [INT16_MIN, INT16_MAX].
 *  Gain 1 preserves full scale; 0 mutes; all uint8_t gains are supported.
 *  Amplification precedes precision reduction and uses an int64_t intermediate.
 *  The application's initial gain is 1; microphone calibration awaits hardware. */
int16_t pcm16_from_i2s_slot(int32_t slot, uint8_t gain);
/** Also report whether saturation was necessary before limiting the value. */
int16_t pcm16_from_i2s_slot_with_clipping(int32_t slot, uint8_t gain, bool *clipped);
