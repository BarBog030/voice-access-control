#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { WAV_HEADER_SIZE = 44 };

/** Build a RIFF/WAVE header for mono, signed 16-bit little-endian PCM.
 *  sample_count is the number of mono samples, not the number of bytes.
 *  Writes exactly WAV_HEADER_SIZE bytes on success; leaves the buffer
 *  unchanged and returns false if arguments or RIFF field sizes are invalid.
 *  Zero samples are allowed, for example when reserving an initial header. */
bool wav_header_build(uint8_t *destination, size_t destination_size,
                      uint32_t sample_rate_hz, uint32_t sample_count);
