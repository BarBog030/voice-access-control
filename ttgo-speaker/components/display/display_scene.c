#include "display_scene.h"

#include <stdio.h>
#include <string.h>
#include "display_font.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 248) << 8) | (((g) & 252) << 3) | ((b) >> 3)))
enum {
    INK = RGB(7, 14, 25), CARD = RGB(13, 27, 42), EDGE = RGB(24, 46, 62),
    WHITE = RGB(231, 244, 249), MUTED = RGB(121, 155, 173),
    CYAN = RGB(45, 224, 211), GREEN = RGB(96, 238, 164),
    AMBER = RGB(255, 190, 90), RED = RGB(255, 104, 119),
};

typedef struct {
    uint16_t *pixels;
    int y, height;
} canvas_t;

const display_region_t *display_scene_dynamic_regions(display_state_t state, size_t *count)
{
    static const display_region_t ready[] = {{78, 105}};
    static const display_region_t recording[] = {{36, 43}, {66, 105}, {110, 114}, {121, 128}};
    static const display_region_t uploading[] = {{28, 67}, {87, 91}, {99, 106}};
    static const display_region_t result[] = {{109, 116}, {132, 135}};
    static const display_region_t busy[] = {{28, 67}};
    *count = 0;
    switch (state) {
    case DISPLAY_READY: *count = 1; return ready;
    case DISPLAY_RECORDING: *count = 4; return recording;
    case DISPLAY_UPLOADING: *count = 3; return uploading;
    case DISPLAY_ACCEPTED: case DISPLAY_REJECTED: *count = 2; return result;
    case DISPLAY_STARTING: case DISPLAY_PREPARING: case DISPLAY_FINALIZING: *count = 1; return busy;
    default: return NULL;
    }
}

static int minimum(int a, int b) { return a < b ? a : b; }
static int maximum(int a, int b) { return a > b ? a : b; }

static uint16_t blend(uint16_t a, uint16_t b, unsigned amount)
{
    const unsigned r = (((a >> 11) * (255 - amount)) + ((b >> 11) * amount)) / 255;
    const unsigned g = ((((a >> 5) & 63) * (255 - amount)) + (((b >> 5) & 63) * amount)) / 255;
    const unsigned blue = (((a & 31) * (255 - amount)) + ((b & 31) * amount)) / 255;
    return (uint16_t)((r << 11) | (g << 5) | blue);
}

static void pixel(canvas_t *c, int x, int y, uint16_t color)
{
    if (x >= 0 && x < DISPLAY_WIDTH && y >= c->y && y < c->y + c->height) {
        c->pixels[(y - c->y) * DISPLAY_WIDTH + x] = color;
    }
}

static void rect(canvas_t *c, int x, int y, int width, int height, uint16_t color)
{
    const int left = maximum(0, x), right = minimum(DISPLAY_WIDTH, x + width);
    const int top = maximum(c->y, y), bottom = minimum(c->y + c->height, y + height);
    for (int py = top; py < bottom; ++py) {
        for (int px = left; px < right; ++px) pixel(c, px, py, color);
    }
}

static void round_rect(canvas_t *c, int x, int y, int width, int height, int r, uint16_t color)
{
    const int top = maximum(c->y, y), bottom = minimum(c->y + c->height, y + height);
    for (int py = top; py < bottom; ++py) {
        for (int px = maximum(0, x); px < minimum(DISPLAY_WIDTH, x + width); ++px) {
            const int dx = px < x + r ? x + r - px : px >= x + width - r ? px - (x + width - r - 1) : 0;
            const int dy = py < y + r ? y + r - py : py >= y + height - r ? py - (y + height - r - 1) : 0;
            if (dx * dx + dy * dy <= r * r) pixel(c, px, py, color);
        }
    }
}

static void line(canvas_t *c, int x0, int y0, int x1, int y1, uint16_t color)
{
    const int dx = x1 >= x0 ? x1 - x0 : x0 - x1;
    const int dy = y1 >= y0 ? y0 - y1 : y1 - y0;
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int error = dx + dy;
    while (1) {
        pixel(c, x0, y0, color);
        if (x0 == x1 && y0 == y1) break;
        const int doubled = 2 * error;
        if (doubled >= dy) { error += dy; x0 += sx; }
        if (doubled <= dx) { error += dx; y0 += sy; }
    }
}

static void circle(canvas_t *c, int x, int y, int radius, uint16_t color)
{
    for (int py = maximum(c->y, y - radius); py <= minimum(c->y + c->height - 1, y + radius); ++py) {
        for (int px = x - radius; px <= x + radius; ++px) {
            if ((px - x) * (px - x) + (py - y) * (py - y) <= radius * radius) pixel(c, px, py, color);
        }
    }
}

static char next_character(const char **text)
{
    const unsigned char *p = (const unsigned char *)*text;
    unsigned value = *p++;
    if (value >= 0xc2 && value <= 0xdf && *p >= 0x80 && *p <= 0xbf) {
        value = ((value & 31) << 6) | (*p++ & 63);
    } else if (value >= 0x80) {
        while (*p >= 0x80 && *p <= 0xbf) ++p;
        value = '?';
    }
    *text = (const char *)p;
    switch (value) {
    case 0x104: case 0x105: return 'A';
    case 0x106: case 0x107: return 'C';
    case 0x118: case 0x119: return 'E';
    case 0x141: case 0x142: return 'L';
    case 0x143: case 0x144: return 'N';
    case 0xd3: case 0xf3: return 'O';
    case 0x15a: case 0x15b: return 'S';
    case 0x179: case 0x17a: case 0x17b: case 0x17c: return 'Z';
    default:
        if (value >= 'a' && value <= 'z') value -= 'a' - 'A';
        return value < 128 ? (char)value : '?';
    }
}

static uint8_t glyph(char ch, int column)
{
    if (ch >= 'A' && ch <= 'Z') return letter_glyphs[ch - 'A'][column];
    if (ch >= '0' && ch <= '9') return digit_glyphs[ch - '0'][column];
    switch (ch) {
    case ' ': return 0;
    case '-': return 0x08;
    case '_': return 0x40;
    case '.': return column == 2 ? 0x40 : 0;
    case ':': return column == 2 ? 0x24 : 0;
    case '/': return (uint8_t)(1u << (5 - column));
    case '%': {
        static const uint8_t percent[] = {0x63, 0x13, 0x08, 0x64, 0x63};
        return percent[column];
    }
    default: {
        static const uint8_t question[] = {2, 1, 0x51, 9, 6};
        return question[column];
    }
    }
}

static void text(canvas_t *c, int x, int y, const char *value, int scale, uint16_t color)
{
    if (y + 7 * scale <= c->y || y >= c->y + c->height) return;
    while (*value && x + 5 * scale <= DISPLAY_WIDTH - 8) {
        const char ch = next_character(&value);
        for (int col = 0; col < 5; ++col) {
            const uint8_t bits = glyph(ch, col);
            for (int row = 0; row < 7; ++row) {
                if (bits & (1u << row)) rect(c, x + col * scale, y + row * scale, scale, scale, color);
            }
        }
        x += 6 * scale;
    }
}

static void wrapped(canvas_t *c, int x, int y, const char *value, int scale, int columns, uint16_t color)
{
    char preview[35] = {0};
    const int limit = minimum(columns * 2, (int)sizeof(preview) - 1);
    int count = 0;
    while (*value && count < limit) preview[count++] = next_character(&value);
    if (*value && count >= 3) memcpy(preview + count - 3, "...", 3);
    if (count > columns) {
        char first[35] = {0};
        memcpy(first, preview, (size_t)columns);
        text(c, x, y, first, scale, color);
        text(c, x, y + 9 * scale, preview + columns, scale, color);
    } else {
        text(c, x, y, preview, scale, color);
    }
}

static void shield(canvas_t *c, int x, int y, uint16_t accent, bool accepted)
{
    if (y + 14 < c->y || y - 14 >= c->y + c->height) return;
    circle(c, x, y, 14, blend(INK, accent, 35));
    const int vx[] = {-9, 0, 9, 8, 0, -8, -9};
    const int vy[] = {-8, -11, -8, 4, 11, 4, -8};
    for (int i = 0; i < 6; ++i) line(c, x + vx[i], y + vy[i], x + vx[i + 1], y + vy[i + 1], accent);
    if (accepted) {
        for (int i = 0; i < 2; ++i) {
            line(c, x - 5, y + i, x - 1, y + 4 + i, accent);
            line(c, x - 1, y + 4 + i, x + 5, y - 3 + i, accent);
        }
    } else {
        line(c, x - 3, y - 3, x + 3, y + 3, accent);
        line(c, x + 3, y - 3, x - 3, y + 3, accent);
    }
}

static void spinner(canvas_t *c, int x, int y, uint32_t elapsed, uint16_t accent)
{
    static const int8_t px[] = {0, 8, 14, 16, 14, 8, 0, -8, -14, -16, -14, -8};
    static const int8_t py[] = {-16, -14, -8, 0, 8, 14, 16, 14, 8, 0, -8, -14};
    const unsigned phase = (elapsed / 85) % 12;
    for (unsigned i = 0; i < 12; ++i) {
        const unsigned age = (phase + 12 - i) % 12;
        circle(c, x + px[i], y + py[i], 2, blend(INK, accent, age < 5 ? 255 - age * 45 : 35));
    }
}

static unsigned progress(const display_scene_t *s)
{
    if (s->total == 0) return 0;
    const uint32_t count = s->completed < s->total ? s->completed : s->total;
    return (unsigned)((uint64_t)count * 1000 / s->total);
}

static void progress_rail(canvas_t *c, int y, unsigned value, uint16_t accent)
{
    round_rect(c, 14, y, 212, 4, 2, EDGE);
    const int length = (int)(212 * value / 1000);
    if (length > 0) round_rect(c, 14, y, length, 4, minimum(2, length / 2), accent);
}

static void steps(canvas_t *c, int active, uint16_t accent)
{
    static const char *labels[] = {"01 CAPTURE", "02 UPLOAD", "03 VERIFY"};
    for (int i = 0; i < 3; ++i) {
        const int x = 14 + i * 74;
        text(c, x, 119, labels[i], 1, i == active ? accent : MUTED);
        rect(c, x, 130, 62, 1, i == active ? accent : EDGE);
    }
}

static void result(canvas_t *c, const display_scene_t *s, uint32_t elapsed, uint16_t accent)
{
    const bool accepted = s->state == DISPLAY_ACCEPTED;
    text(c, 14, 32, accepted ? "IDENTITY VERIFIED" : "NO SPEAKER MATCH", 1, accent);
    shield(c, 208, 37, accent, accepted);
    wrapped(c, 14, 53, s->detail[0] ? s->detail : "TRY AGAIN", 2, 17, WHITE);
    round_rect(c, 12, 99, 216, 27, 5, CARD);
    text(c, 21, 109, "SCORE", 1, MUTED);
    char value[24];
    if (s->has_score) snprintf(value, sizeof(value), "%.4f", s->score);
    else snprintf(value, sizeof(value), "--");
    text(c, 62, 105, value, 2, accent);
    const uint32_t remaining = elapsed < s->result_hold_ms ? (s->result_hold_ms - elapsed + 999) / 1000 : 0;
    char next[20];
    snprintf(next, sizeof(next), "READY IN %uS", (unsigned)remaining);
    text(c, 158, 109, next, 1, MUTED);
    if (s->result_hold_ms) {
        const unsigned left = elapsed >= s->result_hold_ms ? 0 :
            (unsigned)((uint64_t)(s->result_hold_ms - elapsed) * 1000 / s->result_hold_ms);
        rect(c, 14, 132, (int)(212 * left / 1000), 2, accent);
    }
}

void display_audio_levels(const int16_t *samples, size_t count, uint8_t levels[DISPLAY_BARS])
{
    if (levels == NULL) return;
    memset(levels, 0, DISPLAY_BARS);
    if (samples == NULL || count == 0) return;
    for (size_t bin = 0; bin < DISPLAY_BARS; ++bin) {
        const size_t start = bin * count / DISPLAY_BARS;
        const size_t end = (bin + 1) * count / DISPLAY_BARS;
        uint32_t sum = 0;
        for (size_t i = start; i < end; ++i) {
            const int32_t sample = samples[i];
            sum += (uint32_t)(sample < 0 ? -sample : sample);
        }
        uint32_t average = end > start ? sum / (uint32_t)(end - start) : 0;
        if (average < 8) continue;
        unsigned octaves = 0;
        while (average > 31) { average >>= 1; ++octaves; }
        const unsigned level = octaves * 28 + average;
        levels[bin] = (uint8_t)(level < 255 ? level : 255);
    }
}

void display_scene_render(const display_scene_t *s, uint32_t elapsed, int band_y, int band_height, uint16_t *pixels)
{
    if (s == NULL || pixels == NULL || band_y < 0 || band_height < 1 ||
        band_y > DISPLAY_HEIGHT - band_height) return;
    canvas_t c = {.pixels = pixels, .y = band_y, .height = band_height};
    uint16_t accent = s->state == DISPLAY_ACCEPTED ? GREEN :
                      (s->state == DISPLAY_REJECTED || s->state == DISPLAY_SPEECH_REQUIRED) ? AMBER :
                      s->state == DISPLAY_ERROR ? RED : CYAN;
    for (int y = band_y; y < band_y + band_height; ++y) {
        const uint16_t background = blend(INK, CARD, (unsigned)(DISPLAY_HEIGHT - y) * 100 / DISPLAY_HEIGHT);
        rect(&c, 0, y, DISPLAY_WIDTH, 1, background);
        if (y % 12 == 0 && y > 25) {
            for (int x = 12; x < DISPLAY_WIDTH; x += 12) pixel(&c, x, y, blend(background, EDGE, 65));
        }
    }
    rect(&c, 0, 0, DISPLAY_WIDTH, 22, CARD);
    for (int i = 0; i < 4; ++i) {
        const int h = i % 2 ? 10 : 6;
        rect(&c, 12 + i * 4, 11 - h / 2, 2, h, accent);
    }
    text(&c, 34, 8, "TTGO / SPEAKER", 1, WHITE);
    circle(&c, 174, 11, 2, accent);
    text(&c, 182, 8, "VOICE ID", 1, MUTED);
    rect(&c, 12, 21, 216, 1, EDGE);

    switch (s->state) {
    case DISPLAY_READY: {
        text(&c, 14, 34, "YOUR VOICE.", 2, WHITE);
        text(&c, 14, 54, "YOUR ACCESS.", 2, CYAN);
        round_rect(&c, 197, 49, 19, 17, 3, blend(INK, CYAN, 55));
        round_rect(&c, 201, 37, 11, 18, 5, CYAN);
        round_rect(&c, 203, 40, 7, 13, 3, INK);
        rect(&c, 197, 51, 19, 15, CARD);
        rect(&c, 205, 56, 3, 5, CYAN);
        static const uint8_t wave[] = {2, 3, 5, 7, 9, 7, 4, 2, 3, 6, 8, 6, 3, 2, 3, 5};
        for (int i = 0; i < 32; ++i) {
            const int h = wave[(i + elapsed / 140) % 16];
            round_rect(&c, 25 + i * 6, 91 - h / 2, 3, h, 1, blend(EDGE, CYAN, 70 + (unsigned)(i % 5) * 20));
        }
        round_rect(&c, 12, 112, 216, 19, 4, blend(INK, CYAN, 32));
        text(&c, 27, 118, "PRESS BUTTON TO START", 1, CYAN);
        break;
    }
    case DISPLAY_RECORDING: {
        text(&c, 14, 33, "LISTENING", 2, WHITE);
        circle(&c, 191, 39, 3, (elapsed / 400) % 2 ? blend(INK, RED, 100) : RED);
        text(&c, 200, 36, "REC", 1, RED);
        text(&c, 14, 55, "SPEAK NATURALLY", 1, MUTED);
        line(&c, 20, 85, 220, 85, EDGE);
        for (int i = 0; i < DISPLAY_BARS; ++i) {
            const int h = 2 + s->levels[i] * 36 / 255;
            const int x = 25 + i * 6;
            round_rect(&c, x, 85 - h / 2, 3, h, 1, blend(CYAN, GREEN, (unsigned)i * 7));
            if (h > 9) rect(&c, x, 85 - h / 2, 3, 1, WHITE);
        }
        progress_rail(&c, 110, progress(s), CYAN);
        text(&c, 14, 121, "CAPTURING AUDIO", 1, MUTED);
        char timer[24];
        const uint32_t samples = s->completed < s->total ? s->completed : s->total;
        const unsigned tenths = (unsigned)((uint64_t)samples * 10 / 16000);
        const unsigned total = s->total / 16000;
        snprintf(timer, sizeof(timer), "%u.%u / %u.0 S", tenths / 10, tenths % 10, total);
        text(&c, 158, 121, timer, 1, CYAN);
        break;
    }
    case DISPLAY_ACCEPTED: case DISPLAY_REJECTED:
        result(&c, s, elapsed, accent);
        break;
    case DISPLAY_UPLOADING: {
        const bool waiting = s->total == 0;
        const bool verifying = !waiting && s->completed >= s->total;
        text(&c, 14, 35, waiting ? "CONNECTING" : verifying ? "VERIFYING" : "UPLOADING", 2, WHITE);
        text(&c, 14, 60, waiting ? "WAITING FOR NETWORK" : verifying ? "COMPARING YOUR VOICE" : "SENDING VOICE SAMPLE", 1, MUTED);
        spinner(&c, 208, 47, elapsed, CYAN);
        if (waiting || verifying) {
            round_rect(&c, 14, 87, 212, 4, 2, EDGE);
            const int offset = (int)((elapsed / 14) % 160);
            round_rect(&c, 14 + offset, 87, 52, 4, 2, CYAN);
        } else {
            progress_rail(&c, 87, progress(s), CYAN);
            char percent[16];
            snprintf(percent, sizeof(percent), "%u%%", progress(s) / 10);
            text(&c, 188, 99, percent, 1, CYAN);
        }
        steps(&c, verifying ? 2 : 1, CYAN);
        break;
    }
    case DISPLAY_SPEECH_REQUIRED:
        text(&c, 14, 33, "MORE SPEECH NEEDED", 1, AMBER);
        text(&c, 14, 53, "TRY AGAIN", 2, WHITE);
        text(&c, 14, 80, "SPEAK FOR THE FULL 5 SECONDS", 1, MUTED);
        text(&c, 14, 94, "AVOID LONG PAUSES", 1, MUTED);
        round_rect(&c, 12, 112, 216, 19, 4, blend(INK, AMBER, 25));
        text(&c, 20, 118, "NO SCORE - AUDIO TOO SHORT", 1, AMBER);
        break;
    case DISPLAY_ERROR:
        text(&c, 14, 34, "REQUEST FAILED", 2, RED);
        wrapped(&c, 14, 59, s->detail, 1, 33, WHITE);
        text(&c, 14, 90, "PLEASE TRY AGAIN", 1, MUTED);
        round_rect(&c, 12, 112, 216, 19, 4, blend(INK, RED, 25));
        text(&c, 27, 118, "RETURNING TO READY", 1, RED);
        break;
    case DISPLAY_SAVED:
        text(&c, 14, 36, "AUDIO SAVED", 2, GREEN);
        text(&c, 14, 63, "WAV STORED ON DEVICE", 1, MUTED);
        shield(&c, 208, 47, GREEN, true);
        progress_rail(&c, 89, 1000, GREEN);
        steps(&c, 0, GREEN);
        break;
    case DISPLAY_STARTING: case DISPLAY_PREPARING: case DISPLAY_FINALIZING:
        text(&c, 14, 35, s->state == DISPLAY_STARTING ? "VOICE ACCESS" :
             s->state == DISPLAY_PREPARING ? "PREPARING" : "SAVING AUDIO", 2, WHITE);
        text(&c, 14, 62, s->state == DISPLAY_STARTING ? "INITIALIZING DEVICE" :
             s->state == DISPLAY_PREPARING ? "GET READY TO SPEAK" : "FINALIZING YOUR WAV", 1, MUTED);
        spinner(&c, 208, 47, elapsed, CYAN);
        steps(&c, 0, CYAN);
        break;
    default:
        text(&c, 14, 48, "DISPLAY UNAVAILABLE", 1, RED);
        break;
    }
}
