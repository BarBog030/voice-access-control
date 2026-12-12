#include "wav_header.h"

#include <string.h>

enum {
    PCM_CHANNELS = 1,
    PCM_BITS_PER_SAMPLE = 16,
    PCM_BLOCK_ALIGN = 2,
    RIFF_SIZE_OVERHEAD = 36,
};

static void write_le16(uint8_t *destination, uint16_t value)
{
    destination[0] = (uint8_t)value;
    destination[1] = (uint8_t)(value >> 8);
}

static void write_le32(uint8_t *destination, uint32_t value)
{
    for (unsigned int i = 0; i < 4; ++i) {
        destination[i] = (uint8_t)(value >> (8 * i));
    }
}

bool wav_header_build(uint8_t *destination, size_t destination_size,
                      uint32_t sample_rate_hz, uint32_t sample_count)
{
    if (destination == NULL || destination_size < WAV_HEADER_SIZE ||
        sample_rate_hz == 0 || sample_rate_hz > UINT32_MAX / PCM_BLOCK_ALIGN ||
        sample_count > (UINT32_MAX - RIFF_SIZE_OVERHEAD) / PCM_BLOCK_ALIGN) {
        return false;
    }

    const uint32_t data_size = sample_count * PCM_BLOCK_ALIGN;
    const uint32_t byte_rate = sample_rate_hz * PCM_BLOCK_ALIGN;

    memcpy(destination, "RIFF", 4);
    write_le32(destination + 4, data_size + RIFF_SIZE_OVERHEAD);
    memcpy(destination + 8, "WAVE", 4);
    memcpy(destination + 12, "fmt ", 4);
    write_le32(destination + 16, 16);  /* PCM format chunk size. */
    write_le16(destination + 20, 1);   /* Linear PCM format tag. */
    write_le16(destination + 22, PCM_CHANNELS);
    write_le32(destination + 24, sample_rate_hz);
    write_le32(destination + 28, byte_rate);
    write_le16(destination + 32, PCM_BLOCK_ALIGN);
    write_le16(destination + 34, PCM_BITS_PER_SAMPLE);
    memcpy(destination + 36, "data", 4);
    write_le32(destination + 40, data_size);

    return true;
}
