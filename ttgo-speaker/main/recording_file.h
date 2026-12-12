#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/** Owned by recorder_task. Zero-initialize before first use. */
typedef struct {
    int fd;
    bool opened;
    bool write_failed;
    uint32_t pcm_bytes_written;
    uint32_t samples_written;
    uint32_t samples_accepted;
    uint8_t *buffer;
    size_t buffered_bytes;
    uint32_t target_samples;
    char temporary_path[128];
    char final_path[128];
} recording_file_t;

bool recording_file_open(recording_file_t *file, const char *path,
                         uint32_t sample_rate_hz, uint32_t target_samples);
bool recording_file_write(recording_file_t *file, const int16_t *samples, uint32_t count);
/** Fixed target length is encoded in the temporary header at open. Publish only
 * after all PCM has been accepted, flushed, and the file has closed successfully. */
bool recording_file_finish(recording_file_t *file);
void recording_file_abort(recording_file_t *file);
/** Reopen and check all bytes against the diagnostic generator, including EOF. */
bool recording_file_verify_generator(const char *path, uint32_t sample_rate_hz,
                                     uint32_t target_samples, uint8_t gain);
