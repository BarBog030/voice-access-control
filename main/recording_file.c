#include "recording_file.h"

#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include "pcm16.h"
#include "wav_header.h"

enum { FILE_BUFFER_BYTES = 8192 };

static bool write_all(int fd, const void *data, size_t size, uint32_t *byte_counter)
{
    const unsigned char *bytes = data;
    while (size != 0) {
        const ssize_t written = write(fd, bytes, size);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) {
            return false;
        }
        bytes += written;
        size -= written;
        if (byte_counter != NULL) *byte_counter += (uint32_t)written;
    }
    return true;
}

void recording_file_abort(recording_file_t *file)
{
    if (file->opened) {
        close(file->fd);
        file->opened = false;
    }
    free(file->buffer);
    file->buffer = NULL;
    if (file->temporary_path[0] != '\0') {
        remove(file->temporary_path);
    }
}

bool recording_file_open(recording_file_t *file, const char *path,
                         uint32_t sample_rate_hz, uint32_t target_samples)
{
    uint8_t header[WAV_HEADER_SIZE];
    if (file == NULL || path == NULL || file->opened || target_samples == 0 ||
        strlen(path) >= sizeof(file->final_path) ||
        strlen(path) + sizeof(".part") > sizeof(file->temporary_path) ||
        !wav_header_build(header, sizeof(header), sample_rate_hz, target_samples)) {
        return false;
    }
    *file = (recording_file_t){.sample_rate_hz = sample_rate_hz, .target_samples = target_samples};
    strcpy(file->final_path, path);
    snprintf(file->temporary_path, sizeof(file->temporary_path), "%s.part", path);
    file->fd = open(file->temporary_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (file->fd < 0) {
        return false;
    }
    file->opened = true;
    file->buffer = malloc(FILE_BUFFER_BYTES);
    if (file->buffer == NULL) {
        recording_file_abort(file);
        return false;
    }
    memset(header, 0, sizeof(header));
    if (!write_all(file->fd, header, sizeof(header), NULL)) {
        recording_file_abort(file);
        return false;
    }
    return true;
}

static bool flush_pcm(recording_file_t *file)
{
    if (!write_all(file->fd, file->buffer, file->buffered_bytes, &file->pcm_bytes_written)) {
        file->write_failed = true;
        file->samples_written = file->pcm_bytes_written / 2;
        return false;
    }
    file->samples_written = file->pcm_bytes_written / 2;
    file->buffered_bytes = 0;
    return true;
}

static bool buffer_pcm(recording_file_t *file, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    while (size != 0) {
        const size_t available = FILE_BUFFER_BYTES - file->buffered_bytes;
        const size_t count = size < available ? size : available;
        memcpy(file->buffer + file->buffered_bytes, bytes, count);
        file->buffered_bytes += count;
        bytes += count;
        size -= count;
        if (file->buffered_bytes == FILE_BUFFER_BYTES && !flush_pcm(file)) return false;
    }
    return true;
}

bool recording_file_write(recording_file_t *file, const int16_t *samples, uint32_t count)
{
    if (file == NULL || !file->opened || file->write_failed || samples == NULL || count == 0 ||
        count > file->target_samples - file->samples_accepted) {
        return false;
    }
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    /* Batch four 2 KiB audio blocks, reducing SPIFFS index-page rewrites. */
    if (!buffer_pcm(file, samples, (size_t)count * sizeof(*samples))) {
        return false;
    }
#else
    /* Explicit little endian keeps the file format independent of the host CPU. */
    uint8_t bytes[256];
    for (uint32_t offset = 0; offset < count;) {
        const uint32_t remaining = count - offset;
        const uint32_t batch = remaining < sizeof(bytes) / 2 ? remaining : sizeof(bytes) / 2;
        for (uint32_t i = 0; i < batch; ++i) {
            const uint16_t value = (uint16_t)samples[offset + i];
            bytes[2 * i] = (uint8_t)value;
            bytes[2 * i + 1] = (uint8_t)(value >> 8);
        }
        if (!buffer_pcm(file, bytes, batch * 2)) {
            return false;
        }
        offset += batch;
    }
#endif
    file->samples_accepted += count;
    return true;
}

bool recording_file_finish(recording_file_t *file)
{
    uint8_t header[WAV_HEADER_SIZE];
    if (file == NULL || !file->opened) {
        return false;
    }
    bool ok = !file->write_failed && file->samples_accepted == file->target_samples &&
              flush_pcm(file) && file->samples_written == file->target_samples &&
              wav_header_build(header, sizeof(header), file->sample_rate_hz, file->samples_written) &&
              lseek(file->fd, 0, SEEK_SET) == 0 &&
              write_all(file->fd, header, sizeof(header), NULL);
    if (close(file->fd) != 0) {
        ok = false;
    }
    file->opened = false;
    free(file->buffer);
    file->buffer = NULL;
    if (ok) {
        /* SPIFFS does not replace an existing destination in rename(). */
        FILE *previous = fopen(file->final_path, "rb");
        if (previous != NULL) {
            fclose(previous);
            ok = remove(file->final_path) == 0;
        }
        if (ok) {
            ok = rename(file->temporary_path, file->final_path) == 0;
        }
    }
    if (!ok) {
        recording_file_abort(file);
    }
    return ok;
}

bool recording_file_verify_generator(const char *path, uint32_t sample_rate_hz,
                                     uint32_t target_samples, uint8_t gain)
{
    uint8_t expected[WAV_HEADER_SIZE], actual[WAV_HEADER_SIZE];
    if (!wav_header_build(expected, sizeof(expected), sample_rate_hz, target_samples)) {
        return false;
    }
    FILE *stream = fopen(path, "rb");
    if (stream == NULL) {
        return false;
    }
    bool ok = fread(actual, 1, sizeof(actual), stream) == sizeof(actual) &&
              memcmp(expected, actual, sizeof(actual)) == 0;
    uint8_t bytes[256];
    for (uint32_t offset = 0; ok && offset < target_samples;) {
        uint32_t count = target_samples - offset;
        if (count > sizeof(bytes) / 2) {
            count = sizeof(bytes) / 2;
        }
        ok = fread(bytes, 1, count * 2, stream) == count * 2;
        for (uint32_t i = 0; ok && i < count; ++i) {
            const int32_t phase = (int32_t)((offset + i) % 64);
            const uint16_t value = (uint16_t)pcm16_from_i2s_slot((phase - 32) * 16777216, gain);
            ok = bytes[2 * i] == (uint8_t)value && bytes[2 * i + 1] == (uint8_t)(value >> 8);
        }
        offset += count;
    }
    if (ok) {
        ok = fgetc(stream) == EOF && !ferror(stream);
    }
    if (fclose(stream) != 0) {
        ok = false;
    }
    return ok;
}
