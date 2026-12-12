#include "button_debounce.h"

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

static bool test_press(void)
{
    button_debounce_t state = {.high_since = 100, .was_high = true};
    CHECK(!button_debounce_edge(&state, false, 104, 5));
    CHECK(!button_debounce_edge(&state, true, 110, 5));
    CHECK(button_debounce_edge(&state, false, 115, 5));
    CHECK(!button_debounce_edge(&state, false, 500, 5));
    return true;
}

static bool test_bounce(void)
{
    button_debounce_t state = {.was_high = true};
    CHECK(button_debounce_edge(&state, false, 10, 5));
    CHECK(!button_debounce_edge(&state, true, 11, 5));
    CHECK(!button_debounce_edge(&state, false, 12, 5));
    CHECK(!button_debounce_edge(&state, true, 13, 5));
    CHECK(!button_debounce_edge(&state, false, 14, 5));
    CHECK(!button_debounce_edge(&state, false, 50, 5));
    /* Release bounce long after the initial press is still ignored. */
    CHECK(!button_debounce_edge(&state, true, 100, 5));
    CHECK(!button_debounce_edge(&state, false, 101, 5));
    CHECK(!button_debounce_edge(&state, true, 102, 5));
    CHECK(!button_debounce_edge(&state, false, 103, 5));
    CHECK(!button_debounce_edge(&state, true, 104, 5));
    CHECK(button_debounce_edge(&state, false, 109, 5));
    return true;
}

static bool test_held_at_boot(void)
{
    button_debounce_t state = {0};
    CHECK(!button_debounce_edge(&state, false, 100, 5));
    CHECK(!button_debounce_edge(&state, true, 110, 5));
    CHECK(button_debounce_edge(&state, false, 115, 5));
    return true;
}

static bool test_wrap(void)
{
    button_debounce_t state = {.high_since = UINT32_MAX - 2, .was_high = true};
    CHECK(!button_debounce_edge(&state, false, 1, 5));
    state = (button_debounce_t){.high_since = UINT32_MAX - 2, .was_high = true};
    CHECK(button_debounce_edge(&state, false, 2, 5));
    return true;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        bool (*run)(void);
    } tests[] = {
        {"press", test_press},
        {"bounce", test_bounce},
        {"held_at_boot", test_held_at_boot},
        {"wrap", test_wrap},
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
