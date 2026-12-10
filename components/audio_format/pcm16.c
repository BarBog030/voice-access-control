#include "pcm16.h"
#include <stddef.h>

static int64_t divide_round_down(int64_t value, int32_t divisor)
{
    int64_t result = value / divisor;

    /* All callers use a positive divisor. C division truncates toward zero. */
    if (value < 0 && value % divisor != 0) {
        --result;
    }

    return result;
}

int16_t pcm16_from_i2s_slot_with_clipping(int32_t slot, uint8_t gain, bool *clipped)
{
    /* Discard the unused low 8 bits before applying gain. */
    const int32_t sample24 = (int32_t)divide_round_down(slot, 256);
    const int64_t amplified = (int64_t)sample24 * gain;
    int64_t sample = divide_round_down(amplified, 256);
    if (clipped != NULL) {
        *clipped = sample > INT16_MAX || sample < INT16_MIN;
    }

    if (sample > INT16_MAX) {
        sample = INT16_MAX;
    } else if (sample < INT16_MIN) {
        sample = INT16_MIN;
    }

    return (int16_t)sample;
}

int16_t pcm16_from_i2s_slot(int32_t slot, uint8_t gain)
{
    return pcm16_from_i2s_slot_with_clipping(slot, gain, NULL);
}
