#include "wav_header.h"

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

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static bool expect_rejected(size_t buffer_size, uint32_t rate, uint32_t samples)
{
    uint8_t header[WAV_HEADER_SIZE];
    uint8_t original[WAV_HEADER_SIZE];
    memset(header, 0xa5, sizeof(header));
    memcpy(original, header, sizeof(original));

    CHECK(!wav_header_build(header, buffer_size, rate, samples));
    CHECK(memcmp(header, original, sizeof(header)) == 0);
    return true;
}

static bool test_five_seconds(void)
{
    /* Independent byte fixture: 16 kHz, mono PCM16, 80 000 samples. */
    static const uint8_t expected[] = {
        0x52, 0x49, 0x46, 0x46, 0x24, 0x71, 0x02, 0x00,
        0x57, 0x41, 0x56, 0x45, 0x66, 0x6d, 0x74, 0x20,
        0x10, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00,
        0x80, 0x3e, 0x00, 0x00, 0x00, 0x7d, 0x00, 0x00,
        0x02, 0x00, 0x10, 0x00, 0x64, 0x61, 0x74, 0x61,
        0x00, 0x71, 0x02, 0x00,
    };
    uint8_t header[WAV_HEADER_SIZE];

    CHECK(sizeof(expected) == WAV_HEADER_SIZE);
    CHECK(wav_header_build(header, sizeof(header), 16000, 80000));
    CHECK(memcmp(header, expected, sizeof(expected)) == 0);
    return true;
}

static bool test_empty_and_short(void)
{
    uint8_t header[WAV_HEADER_SIZE];

    CHECK(wav_header_build(header, sizeof(header), 16000, 0));
    CHECK(read_le32(header + 4) == 36);
    CHECK(read_le32(header + 40) == 0);

    CHECK(wav_header_build(header, sizeof(header), 16000, 1));
    CHECK(read_le32(header + 4) == 38);
    CHECK(read_le32(header + 40) == 2);

    CHECK(wav_header_build(header, sizeof(header), 44100, 3));
    CHECK(read_le32(header + 4) == 42);
    CHECK(read_le32(header + 24) == 44100);
    CHECK(read_le32(header + 28) == 88200);
    CHECK(read_le32(header + 40) == 6);
    return true;
}

static bool test_buffer_bounds(void)
{
    uint8_t guarded[WAV_HEADER_SIZE + 2];
    memset(guarded, 0xa5, sizeof(guarded));
    CHECK(wav_header_build(guarded + 1, WAV_HEADER_SIZE, 16000, 1));
    CHECK(guarded[0] == 0xa5);
    CHECK(guarded[sizeof(guarded) - 1] == 0xa5);

    uint8_t larger[WAV_HEADER_SIZE + 8];
    memset(larger, 0xa5, sizeof(larger));
    CHECK(wav_header_build(larger, sizeof(larger), 16000, 1));
    for (size_t i = WAV_HEADER_SIZE; i < sizeof(larger); ++i) {
        CHECK(larger[i] == 0xa5);
    }

    CHECK(expect_rejected(WAV_HEADER_SIZE - 1, 16000, 1));
    CHECK(expect_rejected(0, 16000, 1));
    CHECK(!wav_header_build(NULL, WAV_HEADER_SIZE, 16000, 1));
    return true;
}

static bool test_invalid_inputs(void)
{
    CHECK(expect_rejected(WAV_HEADER_SIZE, 0, 80000));
    CHECK(expect_rejected(WAV_HEADER_SIZE, UINT32_MAX / 2u + 1u, 1));
    CHECK(expect_rejected(WAV_HEADER_SIZE, 16000,
                          (UINT32_MAX - 36u) / 2u + 1u));
    CHECK(expect_rejected(WAV_HEADER_SIZE, 16000, UINT32_MAX));
    return true;
}

static bool test_field_limits(void)
{
    uint8_t header[WAV_HEADER_SIZE];
    const uint32_t max_samples = (UINT32_MAX - 36u) / 2u;

    CHECK(wav_header_build(header, sizeof(header), 16000, max_samples));
    CHECK(read_le32(header + 4) == UINT32_MAX - 1u);
    CHECK(read_le32(header + 40) == max_samples * 2u);

    CHECK(wav_header_build(header, sizeof(header), UINT32_MAX / 2u, 0));
    CHECK(read_le32(header + 28) == UINT32_MAX - 1u);
    return true;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        bool (*run)(void);
    } tests[] = {
        {"five_seconds", test_five_seconds},
        {"empty_and_short", test_empty_and_short},
        {"buffer_bounds", test_buffer_bounds},
        {"invalid_inputs", test_invalid_inputs},
        {"field_limits", test_field_limits},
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
