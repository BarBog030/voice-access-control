#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "display_scene.h"

static uint32_t hash(const uint16_t *pixels)
{
    uint32_t value = 2166136261u;
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; ++i) {
        value = (value ^ pixels[i]) * 16777619u;
    }
    return value;
}

static void write_preview(const char *directory, const char *name, const uint16_t *pixels)
{
    char path[1024];
    const int size = snprintf(path, sizeof(path), "%s/%s.ppm", directory, name);
    assert(size > 0 && (size_t)size < sizeof(path));
    FILE *f = fopen(path, "wb");
    assert(f != NULL);
    fprintf(f, "P6\n%d %d\n255\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
    for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; ++i) {
        const uint16_t color = pixels[i];
        const uint8_t rgb[] = {(uint8_t)((color >> 11) * 255 / 31),
                              (uint8_t)(((color >> 5) & 63) * 255 / 63),
                              (uint8_t)((color & 31) * 255 / 31)};
        assert(fwrite(rgb, 1, sizeof(rgb), f) == sizeof(rgb));
    }
    assert(fclose(f) == 0);
}

int main(int argc, char **argv)
{
    const size_t count = DISPLAY_WIDTH * DISPLAY_HEIGHT;
    uint16_t *full = malloc((count + 2) * sizeof(*full));
    uint16_t *striped = malloc((count + 2) * sizeof(*striped));
    assert(full != NULL && striped != NULL);
    uint32_t hashes[DISPLAY_STATE_COUNT];
    static const char *names[] = {"starting", "ready", "preparing", "recording",
        "saving", "uploading", "accepted", "rejected", "local", "error", "speech-required"};
    for (int state = 0; state < DISPLAY_STATE_COUNT; ++state) {
        display_scene_t scene = {.state = (display_state_t)state, .has_score = true,
            .score = state == DISPLAY_ACCEPTED ? 0.7328 : 0.4317,
            .completed = 44800, .total = 80000, .result_hold_ms = 4000};
        snprintf(scene.detail, sizeof(scene.detail), "%s", state == DISPLAY_ACCEPTED ? "BARBOG" :
            state == DISPLAY_ERROR ? "SERVER HTTP 503" : "TRY AGAIN");
        for (int i = 0; i < DISPLAY_BARS; ++i) scene.levels[i] = (uint8_t)((i * 73 + 47) % 256);
        full[0] = striped[0] = 0xa55a;
        full[count + 1] = striped[count + 1] = 0x5aa5;
        display_scene_render(&scene, 1200, 0, DISPLAY_HEIGHT, full + 1);
        for (int y = 0; y < DISPLAY_HEIGHT; y += 8) {
            const int height = DISPLAY_HEIGHT - y < 8 ? DISPLAY_HEIGHT - y : 8;
            display_scene_render(&scene, 1200, y, height, striped + 1 + y * DISPLAY_WIDTH);
        }
        assert(full[0] == 0xa55a && striped[0] == 0xa55a);
        assert(full[count + 1] == 0x5aa5 && striped[count + 1] == 0x5aa5);
        assert(memcmp(full, striped, (count + 2) * sizeof(*full)) == 0);
        hashes[state] = hash(full + 1);
        for (int i = 0; i < state; ++i) assert(hashes[i] != hashes[state]);
        if (argc == 2) write_preview(argv[1], names[state], full + 1);
        /* Optimized updates must produce the exact next complete frame. */
        if (state == DISPLAY_RECORDING || state == DISPLAY_UPLOADING) scene.completed += 1600;
        if (state == DISPLAY_RECORDING) {
            for (int i = 0; i < DISPLAY_BARS; ++i) scene.levels[i] ^= 0xff;
        }
        size_t region_count = 0;
        const display_region_t *regions = display_scene_dynamic_regions(scene.state, &region_count);
        for (size_t i = 0; i < region_count; ++i) {
            display_scene_render(&scene, 2600, regions[i].top, regions[i].bottom - regions[i].top,
                                  striped + 1 + regions[i].top * DISPLAY_WIDTH);
        }
        display_scene_render(&scene, 2600, 0, DISPLAY_HEIGHT, full + 1);
        assert(memcmp(full, striped, (count + 2) * sizeof(*full)) == 0);
    }
    display_scene_t special = {.state = DISPLAY_ACCEPTED, .has_score = true,
        .score = -0.1234, .result_hold_ms = 4000};
    memset(special.detail, 'W', sizeof(special.detail) - 1);
    display_scene_render(&special, UINT32_MAX, 0, DISPLAY_HEIGHT, full + 1);
    assert(full[0] == 0xa55a && full[count + 1] == 0x5aa5);
    if (argc == 2) write_preview(argv[1], "long-name-negative-score", full + 1);
    snprintf(special.detail, sizeof(special.detail), "%s", "Bartłomiej Bogusz");
    special.has_score = false;
    display_scene_render(&special, 0, 0, DISPLAY_HEIGHT, full + 1);
    if (argc == 2) write_preview(argv[1], "no-score-polish-name", full + 1);
    special.state = DISPLAY_UPLOADING;
    special.total = special.completed = 160044;
    display_scene_render(&special, 1200, 0, DISPLAY_HEIGHT, full + 1);
    if (argc == 2) write_preview(argv[1], "verifying", full + 1);
    special.total = 0;
    display_scene_render(&special, 1200, 0, DISPLAY_HEIGHT, full + 1);
    if (argc == 2) write_preview(argv[1], "connecting", full + 1);

    int16_t pcm[1024] = {0};
    uint8_t levels[DISPLAY_BARS + 2];
    levels[0] = 17; levels[DISPLAY_BARS + 1] = 29;
    display_audio_levels(pcm, 1024, levels + 1);
    for (int i = 1; i <= DISPLAY_BARS; ++i) assert(levels[i] == 0);
    for (int i = 0; i < 1024; ++i) pcm[i] = INT16_MIN;
    display_audio_levels(pcm, 1024, levels + 1);
    for (int i = 1; i <= DISPLAY_BARS; ++i) assert(levels[i] == 255);
    display_audio_levels(pcm, 1, levels + 1);
    assert(levels[DISPLAY_BARS] == 255);
    display_audio_levels(NULL, 0, levels + 1);
    for (int i = 1; i <= DISPLAY_BARS; ++i) assert(levels[i] == 0);
    assert(levels[0] == 17 && levels[DISPLAY_BARS + 1] == 29);
    free(striped);
    free(full);
    puts("UI PASS: band/full-frame equivalence, bounds, states, UTF-8, score and PCM envelope");
    return 0;
}
