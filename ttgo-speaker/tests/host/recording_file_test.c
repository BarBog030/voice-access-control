#define _POSIX_C_SOURCE 200809L
#include "recording_file.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "CHECK failed at %s:%d: %s\n", __FILE__, __LINE__, #condition); \
    return 1; } } while (0)

int main(void)
{
    char directory[] = "/tmp/ttgo-wav-XXXXXX";
    CHECK(mkdtemp(directory) != NULL);
    char path[128], temporary[128];
    CHECK(snprintf(path, sizeof(path), "%s/audio.wav", directory) > 0);
    CHECK(snprintf(temporary, sizeof(temporary), "%s.part", path) > 0);
    recording_file_t file = {0};
    const int16_t samples[] = {-32768, -1, 0, 32767};
    CHECK(recording_file_open(&file, path, 16000, 4));
    CHECK(access(path, F_OK) != 0);
    CHECK(recording_file_write(&file, samples, 2));
    CHECK(recording_file_write(&file, samples + 2, 2));
    CHECK(file.samples_accepted == 4 && file.buffered_bytes == 8);
    CHECK(recording_file_finish(&file));
    CHECK(file.pcm_bytes_written == 8 && file.samples_written == 4);
    CHECK(access(temporary, F_OK) != 0);
    FILE *readback = fopen(path, "rb");
    CHECK(readback != NULL);
    unsigned char bytes[52];
    CHECK(fread(bytes, 1, sizeof(bytes), readback) == sizeof(bytes));
    CHECK(memcmp(bytes, "RIFF", 4) == 0 && bytes[4] == 44);
    CHECK(memcmp(bytes + 36, "data\x08\0\0\0", 8) == 0);
    const unsigned char expected[] = {0, 128, 255, 255, 0, 0, 255, 127};
    CHECK(memcmp(bytes + 44, expected, sizeof(expected)) == 0);
    CHECK(fgetc(readback) == EOF);
    CHECK(fclose(readback) == 0);

    /* A short or oversized recording must not replace the previous valid WAV. */
    CHECK(recording_file_open(&file, path, 16000, 4));
    CHECK(!recording_file_write(&file, samples, 5));
    CHECK(recording_file_write(&file, samples, 2));
    CHECK(!recording_file_finish(&file));
    CHECK(access(temporary, F_OK) != 0 && access(path, F_OK) == 0);
    readback = fopen(path, "rb");
    unsigned char preserved[sizeof(bytes)];
    CHECK(readback != NULL && fread(preserved, 1, sizeof(preserved), readback) == sizeof(preserved));
    CHECK(memcmp(preserved, bytes, sizeof(bytes)) == 0 && fgetc(readback) == EOF);
    CHECK(fclose(readback) == 0);
    CHECK(recording_file_open(&file, path, 16000, 4));
    recording_file_abort(&file);
    CHECK(!file.opened && access(temporary, F_OK) != 0);

    /* Reopen and verify a generator file, then detect corruption and trailing data. */
    int16_t saw[64];
    for (int i = 0; i < 64; ++i) saw[i] = (int16_t)((i - 32) * 256);
    CHECK(recording_file_open(&file, path, 16000, 64));
    CHECK(recording_file_write(&file, saw, 64));
    CHECK(recording_file_finish(&file));
    CHECK(recording_file_verify_generator(path, 16000, 64, 1));
    CHECK(!recording_file_verify_generator(path, 16000, 64, 2));
    readback = fopen(path, "ab");
    CHECK(readback != NULL && fputc(0, readback) != EOF && fclose(readback) == 0);
    CHECK(!recording_file_verify_generator(path, 16000, 64, 1));
    CHECK(recording_file_open(&file, path, 16000, 80000));
    int16_t block[1024];
    for (unsigned offset = 0; offset < 80000;) {
        const unsigned count = 80000 - offset < 1024 ? 80000 - offset : 1024;
        for (unsigned i = 0; i < count; ++i) block[i] = (int16_t)(((int)((offset + i) % 64) - 32) * 256);
        CHECK(recording_file_write(&file, block, count));
        offset += count;
    }
    CHECK(recording_file_finish(&file));
    CHECK(file.pcm_bytes_written == 160000 && file.buffer == NULL);
    CHECK(recording_file_verify_generator(path, 16000, 80000, 1));
    /* A failed publication must retain the existing destination and remove .part. */
    CHECK(remove(path) == 0 && mkdir(path, 0700) == 0);
    CHECK(recording_file_open(&file, path, 16000, 4));
    CHECK(recording_file_write(&file, samples, 4));
    CHECK(!recording_file_finish(&file));
    CHECK(access(temporary, F_OK) != 0 && rmdir(path) == 0 && rmdir(directory) == 0);
    /* Real write failure, not a mock of the writer implementation. */
    file = (recording_file_t){.fd = open("/dev/full", O_WRONLY), .opened = true,
        .target_samples = 4, .buffer = malloc(8192)};
    CHECK(file.fd >= 0);
    CHECK(file.buffer != NULL && recording_file_write(&file, samples, 4));
    CHECK(!recording_file_finish(&file));
    CHECK(file.samples_written == 0);
    CHECK(file.pcm_bytes_written == 0 && file.write_failed);
    recording_file_abort(&file);
    return 0;
}
