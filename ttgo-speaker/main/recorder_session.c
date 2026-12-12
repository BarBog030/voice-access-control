#include "recorder_session.h"

#include <stddef.h>

bool recorder_session_begin(recorder_session_t *session, uint32_t target_samples,
                            uint32_t block_samples)
{
    if (session == NULL || session->state != RECORDER_IDLE || target_samples == 0 ||
        block_samples == 0 || block_samples > AUDIO_BLOCK_CAPACITY) {
        return false;
    }
    *session = (recorder_session_t){
        .state = RECORDER_RECORDING,
        .target_samples = target_samples,
        .block_samples = block_samples,
    };
    return true;
}

static recorder_action_t reject_data(recorder_session_t *session,
                                      recorder_error_t error)
{
    session->error = error;
    session->state = RECORDER_DRAINING;
    return RECORDER_CANCEL_CAPTURE;
}

recorder_action_t recorder_session_fail(recorder_session_t *session, recorder_error_t error)
{
    if (session == NULL || session->state != RECORDER_RECORDING || error == RECORDER_ERROR_NONE) {
        return RECORDER_CONTINUE;
    }
    return reject_data(session, error);
}

recorder_action_t recorder_session_accept(recorder_session_t *session,
                                          const audio_message_t *message)
{
    if (session == NULL || (session->state != RECORDER_RECORDING &&
                            session->state != RECORDER_DRAINING)) {
        return RECORDER_CONTINUE;
    }
    if (message == NULL) {
        return session->state == RECORDER_DRAINING
                   ? RECORDER_CONTINUE
                   : reject_data(session, RECORDER_ERROR_INVALID_MESSAGE);
    }

    if (message->type == AUDIO_MESSAGE_END || message->type == AUDIO_MESSAGE_ERROR) {
        if (message->type == AUDIO_MESSAGE_ERROR) {
            session->capture_error = message->error;
        }
        /* Preserve the first failure if we were already discarding data. */
        if (session->error == RECORDER_ERROR_NONE) {
            if (message->block.sample_count != 0 ||
                (message->type == AUDIO_MESSAGE_END && message->error != 0) ||
                (message->type == AUDIO_MESSAGE_ERROR && message->error == 0)) {
                session->error = RECORDER_ERROR_INVALID_MESSAGE;
            } else if (message->type == AUDIO_MESSAGE_ERROR) {
                session->error = RECORDER_ERROR_CAPTURE;
            } else if (session->received_samples != session->target_samples) {
                session->error = RECORDER_ERROR_INCOMPLETE;
            }
        }
        session->state = RECORDER_FINALIZING;
        return RECORDER_FINISHED;
    }

    if (session->state == RECORDER_DRAINING) {
        return RECORDER_CONTINUE;
    }
    if (message->type != AUDIO_MESSAGE_DATA || message->error != 0) {
        return reject_data(session, RECORDER_ERROR_INVALID_MESSAGE);
    }
    const uint32_t count = message->block.sample_count;
    if (count == 0 || count > session->block_samples ||
        count > session->target_samples - session->received_samples) {
        return reject_data(session, RECORDER_ERROR_INVALID_BLOCK);
    }
    for (uint32_t i = 0; i < count; ++i) {
        session->sample_sum += message->block.samples[i];
    }
    session->received_samples += count;
    ++session->received_blocks;
    /* Reaching the target is not completion: END is still required. */
    return RECORDER_CONTINUE;
}

bool recorder_session_finish(recorder_session_t *session)
{
    if (session == NULL || session->state != RECORDER_FINALIZING) {
        return false;
    }
    session->state = RECORDER_IDLE;
    return true;
}
