#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "display_state.h"

/** Initialize the panel and its UI task before recorder_task is created. */
esp_err_t display_init(void);
/** Publish the latest screen without waiting for drawing. UI owns SPI/DMA.
 * Basic Latin font; Polish letters are transliterated, other glyphs show '?'. */
void display_show(display_state_t state, const char *detail);
/** Result screen: up to two name lines and an optional best cosine score.
 * Score is diagnostic only; the server decides acceptance. */
void display_show_result(display_state_t state, const char *detail, bool has_score, double score);
/** Recording telemetry; computes a small amplitude envelope, never retains PCM. */
void display_recording_progress(const int16_t *samples, uint32_t count,
                                uint32_t received, uint32_t target);
/** File payload progress; total sent means waiting for the server decision. */
void display_upload_progress(uint32_t sent, uint32_t total);
