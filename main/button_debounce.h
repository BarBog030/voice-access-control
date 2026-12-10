#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t high_since;
    bool was_high;
} button_debounce_t;

/** Accept a falling edge only after the preceding high interval was long
 *  enough. Owner: GPIO ISR; initialize before enabling the interrupt. */
bool button_debounce_edge(button_debounce_t *state, bool high, uint32_t now,
                           uint32_t minimum_high_ticks);
