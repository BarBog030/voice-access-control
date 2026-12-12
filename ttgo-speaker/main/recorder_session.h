#pragma once

#include <stdbool.h>
#include "audio_message.h"

typedef enum {
    RECORDER_IDLE,
    RECORDER_RECORDING,
    RECORDER_DRAINING,
    RECORDER_FINALIZING,
} recorder_state_t;

typedef enum {
    RECORDER_ERROR_NONE,
    RECORDER_ERROR_INVALID_MESSAGE,
    RECORDER_ERROR_INVALID_BLOCK,
    RECORDER_ERROR_INCOMPLETE,
    RECORDER_ERROR_CAPTURE,
    RECORDER_ERROR_STORAGE,
} recorder_error_t;

typedef enum {
    RECORDER_CONTINUE,
    RECORDER_CANCEL_CAPTURE,
    RECORDER_FINISHED,
} recorder_action_t;

/** Owned by recorder_task only. Initialize to {0}; no synchronization inside. */
typedef struct {
    recorder_state_t state;
    recorder_error_t error;
    int32_t capture_error;
    uint32_t target_samples;
    uint32_t block_samples;
    uint32_t received_samples;
    uint32_t received_blocks;
    int64_t sample_sum;
} recorder_session_t;

bool recorder_session_begin(recorder_session_t *session, uint32_t target_samples,
                            uint32_t block_samples);
recorder_action_t recorder_session_accept(recorder_session_t *session,
                                          const audio_message_t *message);
/** Call only after handling the terminal result and releasing session resources. */
bool recorder_session_finish(recorder_session_t *session);
/** Fail from the consumer (e.g. disk full), then keep receiving to END/ERROR. */
recorder_action_t recorder_session_fail(recorder_session_t *session, recorder_error_t error);
