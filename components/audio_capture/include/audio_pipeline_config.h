#pragma once

/* Initial resource budget; validate queue depth and stack use on hardware. */
enum {
    AUDIO_QUEUE_LENGTH = 8,
    AUDIO_QUEUE_SEND_TIMEOUT_MS = 50,
    AUDIO_QUEUE_RECEIVE_TIMEOUT_MS = 100,
    AUDIO_CAPTURE_STACK_BYTES = 8192,
    RECORDER_STACK_BYTES = 8192,
    AUDIO_CAPTURE_PRIORITY = 2,
    RECORDER_PRIORITY = 2,
};
