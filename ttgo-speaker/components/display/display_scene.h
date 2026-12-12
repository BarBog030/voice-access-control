#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "display_state.h"

enum { DISPLAY_WIDTH = 240, DISPLAY_HEIGHT = 135, DISPLAY_BARS = 32 };

/* A complete snapshot: coalescing old updates never loses a required command. */
typedef struct {
    display_state_t state;
    char detail[129];
    bool has_score;
    double score;
    uint32_t completed;
    uint32_t total;
    uint8_t levels[DISPLAY_BARS];
    uint32_t result_hold_ms;
} display_scene_t;

typedef struct { uint8_t top, bottom; } display_region_t;
/** Regions that can change without a state/phase transition. */
const display_region_t *display_scene_dynamic_regions(display_state_t state, size_t *count);

/* Pure C renderer, logical RGB565. The panel adapter swaps bytes for SPI.
 * Only the requested band is touched; no framebuffer or allocation required. */
void display_scene_render(const display_scene_t *scene, uint32_t elapsed_ms,
                          int band_y, int band_height, uint16_t *pixels);
/* Time-domain amplitude bins, not a frequency spectrum; input is read-only. */
void display_audio_levels(const int16_t *samples, size_t count,
                          uint8_t levels[DISPLAY_BARS]);
