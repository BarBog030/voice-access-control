#include "recorder_session.h"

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

static bool test_complete(void)
{
    recorder_session_t session = {0};
    audio_message_t message = {.type = AUDIO_MESSAGE_DATA};
    CHECK(recorder_session_begin(&session, 80000, 1024));
    CHECK(!recorder_session_begin(&session, 80000, 1024));
    uint32_t first = 0;
    while (first < 80000) {
        const uint32_t count = 80000 - first < 1024 ? 80000 - first : 1024;
        message.block.sample_count = count;
        for (uint32_t i = 0; i < count; ++i) {
            message.block.samples[i] = (int16_t)(((int32_t)((first + i) % 64) - 32) * 256);
        }
        CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
        first += count;
    }
    CHECK(session.received_samples == 80000);
    CHECK(session.received_blocks == 79);
    CHECK(session.sample_sum == -10240000);
    CHECK(session.state == RECORDER_RECORDING);
    CHECK(!recorder_session_finish(&session));
    message.type = AUDIO_MESSAGE_END;
    message.block.sample_count = 0;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.state == RECORDER_FINALIZING);
    CHECK(session.error == RECORDER_ERROR_NONE);
    CHECK(!recorder_session_begin(&session, 80000, 1024));
    CHECK(recorder_session_finish(&session));
    CHECK(session.state == RECORDER_IDLE);
    return true;
}

static bool test_terminal_failures(void)
{
    recorder_session_t session = {0};
    audio_message_t message = {.type = AUDIO_MESSAGE_END};
    CHECK(recorder_session_begin(&session, 4, 4));
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_INCOMPLETE);
    CHECK(recorder_session_finish(&session));

    CHECK(recorder_session_begin(&session, 4, 4));
    message.type = AUDIO_MESSAGE_DATA;
    message.block.sample_count = 4;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
    message.type = AUDIO_MESSAGE_ERROR;
    message.error = 1234;
    message.block.sample_count = 0;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_CAPTURE);
    CHECK(session.capture_error == 1234);
    CHECK(recorder_session_finish(&session));

    CHECK(recorder_session_begin(&session, 4, 4));
    message.type = AUDIO_MESSAGE_END;
    message.error = 0;
    message.block.sample_count = 1;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_INVALID_MESSAGE);
    CHECK(recorder_session_finish(&session));
    CHECK(recorder_session_begin(&session, 4, 4));
    message.block.sample_count = 0;
    message.error = 7; /* An END carrying an error cannot be successful. */
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_INVALID_MESSAGE);
    return true;
}

static bool test_invalid_blocks(void)
{
    const uint32_t invalid_counts[] = {0, 5, AUDIO_BLOCK_CAPACITY + 1, UINT32_MAX};
    for (size_t i = 0; i < sizeof(invalid_counts) / sizeof(invalid_counts[0]); ++i) {
        recorder_session_t session = {0};
        audio_message_t message = {.type = AUDIO_MESSAGE_DATA};
        CHECK(recorder_session_begin(&session, 4, 4));
        message.block.sample_count = invalid_counts[i];
        CHECK(recorder_session_accept(&session, &message) == RECORDER_CANCEL_CAPTURE);
        CHECK(session.state == RECORDER_DRAINING);
        CHECK(session.error == RECORDER_ERROR_INVALID_BLOCK);
        CHECK(session.received_samples == 0);
        message.block.sample_count = 4;
        CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
        CHECK(session.received_samples == 0);
        message.type = AUDIO_MESSAGE_ERROR;
        message.error = -1;
        message.block.sample_count = 0;
        CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
        CHECK(session.error == RECORDER_ERROR_INVALID_BLOCK);
        CHECK(recorder_session_finish(&session));
    }
    /* A block can fit its buffer while exceeding the remaining session size. */
    recorder_session_t session = {0};
    audio_message_t message = {.type = AUDIO_MESSAGE_DATA};
    CHECK(recorder_session_begin(&session, 3, 4));
    message.block.sample_count = 2;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CANCEL_CAPTURE);
    CHECK(session.received_samples == 2);
    return true;
}

static bool test_message_validation(void)
{
    recorder_session_t session = {0};
    CHECK(!recorder_session_begin(NULL, 4, 4));
    CHECK(!recorder_session_begin(&session, 0, 4));
    CHECK(!recorder_session_begin(&session, 4, 0));
    CHECK(!recorder_session_begin(&session, 4, AUDIO_BLOCK_CAPACITY + 1));
    CHECK(!recorder_session_finish(&session));
    CHECK(recorder_session_accept(&session, NULL) == RECORDER_CONTINUE);
    CHECK(recorder_session_begin(&session, 4, 4));
    audio_message_t message = {.type = (audio_message_type_t)99};
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CANCEL_CAPTURE);
    CHECK(session.error == RECORDER_ERROR_INVALID_MESSAGE);
    CHECK(recorder_session_accept(&session, NULL) == RECORDER_CONTINUE);
    message.type = AUDIO_MESSAGE_END;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_INVALID_MESSAGE);
    CHECK(recorder_session_finish(&session));

    CHECK(recorder_session_begin(&session, 4, 4));
    message.type = AUDIO_MESSAGE_DATA;
    message.error = 7;
    message.block.sample_count = 4;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CANCEL_CAPTURE);
    message.type = AUDIO_MESSAGE_ERROR;
    message.block.sample_count = 0;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(recorder_session_finish(&session));

    CHECK(recorder_session_begin(&session, 4, 4));
    message.error = 0; /* ERROR must carry a nonzero error code. */
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_INVALID_MESSAGE);
    return true;
}

static bool test_recovery(void)
{
    recorder_session_t session = {0};
    audio_message_t message = {.type = AUDIO_MESSAGE_DATA};
    CHECK(recorder_session_begin(&session, 4, 4));
    message.block.sample_count = 2;
    message.block.samples[0] = 100;
    message.block.samples[1] = -20;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
    message.type = AUDIO_MESSAGE_ERROR;
    message.error = 1234;
    message.block.sample_count = 0;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(recorder_session_finish(&session));

    CHECK(recorder_session_begin(&session, 1, 4));
    CHECK(session.error == RECORDER_ERROR_NONE);
    CHECK(session.capture_error == 0);
    CHECK(session.received_samples == 0);
    CHECK(session.received_blocks == 0);
    CHECK(session.sample_sum == 0);
    message.type = AUDIO_MESSAGE_DATA;
    message.error = 0;
    message.block.sample_count = 1;
    message.block.samples[0] = 42;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
    CHECK(session.sample_sum == 42); /* Ignore all other values in the array. */
    message.type = AUDIO_MESSAGE_END;
    message.block.sample_count = 0;
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_NONE);
    CHECK(recorder_session_accept(&session, NULL) == RECORDER_CONTINUE);
    CHECK(recorder_session_finish(&session));
    return true;
}

static bool test_storage_failure(void)
{
    recorder_session_t session = {0};
    CHECK(recorder_session_begin(&session, 4, 4));
    CHECK(recorder_session_fail(&session, RECORDER_ERROR_STORAGE) == RECORDER_CANCEL_CAPTURE);
    CHECK(session.state == RECORDER_DRAINING);
    audio_message_t message = {.type = AUDIO_MESSAGE_DATA, .block.sample_count = 4};
    CHECK(recorder_session_accept(&session, &message) == RECORDER_CONTINUE);
    CHECK(session.received_samples == 0);
    message = (audio_message_t){.type = AUDIO_MESSAGE_ERROR, .error = 123};
    CHECK(recorder_session_accept(&session, &message) == RECORDER_FINISHED);
    CHECK(session.error == RECORDER_ERROR_STORAGE && session.capture_error == 123);
    CHECK(recorder_session_finish(&session));
    CHECK(recorder_session_begin(&session, 4, 4));
    CHECK(session.error == RECORDER_ERROR_NONE);
    return true;
}

int main(int argc, char **argv)
{
    static const struct {
        const char *name;
        bool (*run)(void);
    } tests[] = {
        {"complete", test_complete},
        {"terminal_failures", test_terminal_failures},
        {"invalid_blocks", test_invalid_blocks},
        {"message_validation", test_message_validation},
        {"recovery", test_recovery},
        {"storage_failure", test_storage_failure},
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
