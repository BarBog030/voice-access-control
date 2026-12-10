#include "button_debounce.h"

bool button_debounce_edge(button_debounce_t *state, bool high, uint32_t now,
                           uint32_t minimum_high_ticks)
{
    if (high) {
        state->high_since = now;
        state->was_high = true;
        return false;
    }
    const bool accepted = state->was_high &&
        (uint32_t)(now - state->high_since) >= minimum_high_ticks;
    state->was_high = false;
    return accepted;
}
