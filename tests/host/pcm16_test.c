#include "pcm16.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                        \
    do {                                                                        \
        if (!(condition)) {                                                     \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);       \
            return false;                                                       \
        }                                                                       \
    } while (0)

static bool test_zero_and_small(void)
{
    CHECK(pcm16_from_i2s_slot(0, 1) == 0);
    CHECK(pcm16_from_i2s_slot(1, 1) == 0);
    CHECK(pcm16_from_i2s_slot(65535, 1) == 0);
    CHECK(pcm16_from_i2s_slot(65536, 1) == 1);
    CHECK(pcm16_from_i2s_slot(131071, 1) == 1);
    CHECK(pcm16_from_i2s_slot(131072, 1) == 2);
    return true;
}

static bool test_signed_rounding(void)
{
    CHECK(pcm16_from_i2s_slot(-1, 1) == -1);
    CHECK(pcm16_from_i2s_slot(-65535, 1) == -1);
    CHECK(pcm16_from_i2s_slot(-65536, 1) == -1);
    CHECK(pcm16_from_i2s_slot(-65537, 1) == -2);
    CHECK(pcm16_from_i2s_slot(-131071, 1) == -2);
    CHECK(pcm16_from_i2s_slot(-131072, 1) == -2);
    CHECK(pcm16_from_i2s_slot(-131073, 1) == -3);
    return true;
}

static bool test_saturation(void)
{
    CHECK(pcm16_from_i2s_slot(INT32_MAX, 1) == INT16_MAX);
    CHECK(pcm16_from_i2s_slot(INT32_MIN, 1) == INT16_MIN);
    CHECK(pcm16_from_i2s_slot(134209536, 16) == 32766);
    CHECK(pcm16_from_i2s_slot(134213632, 16) == INT16_MAX);
    CHECK(pcm16_from_i2s_slot(134217728, 16) == INT16_MAX);
    CHECK(pcm16_from_i2s_slot(-134213632, 16) == -32767);
    CHECK(pcm16_from_i2s_slot(-134217728, 16) == INT16_MIN);
    CHECK(pcm16_from_i2s_slot(-134221824, 16) == INT16_MIN);
    CHECK(pcm16_from_i2s_slot(INT32_MAX, UINT8_MAX) == INT16_MAX);
    CHECK(pcm16_from_i2s_slot(INT32_MIN, UINT8_MAX) == INT16_MIN);
    return true;
}

static bool test_slot_layout(void)
{
    /* Signed 24-bit values 4096 and -4096, each followed by 8 padding bits. */
    CHECK(pcm16_from_i2s_slot(1048576, 1) == 16);
    CHECK(pcm16_from_i2s_slot(-1048576, 1) == -16);
    CHECK(pcm16_from_i2s_slot(256, 1) == 0);
    CHECK(pcm16_from_i2s_slot(-256, 1) == -1);

    /* Unused low 8 bits do not change the decoded value. */
    CHECK(pcm16_from_i2s_slot(1048576 + 255, 1) == 16);
    CHECK(pcm16_from_i2s_slot(-1048576 + 255, 1) == -16);
    /* A non-power-of-two gain must not amplify the discarded bits. */
    CHECK(pcm16_from_i2s_slot(21760, 3) == 0);
    CHECK(pcm16_from_i2s_slot(21760 + 255, 3) == 0);
    CHECK(pcm16_from_i2s_slot(-22016, 3) == -2);
    CHECK(pcm16_from_i2s_slot(-22016 + 255, 3) == -2);
    return true;
}

static bool test_gain(void)
{
    CHECK(pcm16_from_i2s_slot(1048576, 0) == 0);
    CHECK(pcm16_from_i2s_slot(INT32_MIN, 0) == 0);
    CHECK(pcm16_from_i2s_slot(1048576, 2) == 32);
    CHECK(pcm16_from_i2s_slot(1048576, 4) == 64);
    CHECK(pcm16_from_i2s_slot(1048576, 8) == 128);
    CHECK(pcm16_from_i2s_slot(1048576, 16) == 256);
    CHECK(pcm16_from_i2s_slot(1048576, UINT8_MAX) == 4080);
    CHECK(pcm16_from_i2s_slot(-1048576, 16) == -256);
    /* Gain is applied before reducing precision, preserving small signals. */
    CHECK(pcm16_from_i2s_slot(32512, 1) == 0);
    CHECK(pcm16_from_i2s_slot(32512, 16) == 7);
    CHECK(pcm16_from_i2s_slot(-32768, 16) == -8);
    return true;
}

static bool test_clipping_report(void)
{
    bool clipped = true;
    CHECK(pcm16_from_i2s_slot_with_clipping(INT32_MAX, 1, &clipped) == INT16_MAX);
    CHECK(!clipped); /* Exactly full scale does not require limiting. */
    CHECK(pcm16_from_i2s_slot_with_clipping(INT32_MIN, 1, &clipped) == INT16_MIN);
    CHECK(!clipped);
    CHECK(pcm16_from_i2s_slot_with_clipping(INT32_MAX, 2, &clipped) == INT16_MAX);
    CHECK(clipped);
    CHECK(pcm16_from_i2s_slot_with_clipping(INT32_MIN, 2, &clipped) == INT16_MIN);
    CHECK(clipped);
    CHECK(pcm16_from_i2s_slot_with_clipping(-65537, 1, &clipped) == -2);
    CHECK(!clipped);
    return true;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        bool (*run)(void);
    } tests[] = {
        {"zero_and_small", test_zero_and_small},
        {"signed_rounding", test_signed_rounding},
        {"saturation", test_saturation},
        {"slot_layout", test_slot_layout},
        {"gain", test_gain},
        {"clipping_report", test_clipping_report},
    };

    if (argc != 2) {
        fprintf(stderr, "Usage: %s <test-name>\n", argv[0]);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (strcmp(argv[1], tests[i].name) == 0) {
            return tests[i].run() ? EXIT_SUCCESS : EXIT_FAILURE;
        }
    }
    fprintf(stderr, "Unknown test: %s\n", argv[1]);
    return EXIT_FAILURE;
}
