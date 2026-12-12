# Verification

[Overview](../README.md) · [Architecture](ARCHITECTURE.md)

Classic TTGO T-Display, ESP32-D0WDQ6-V3,
4 MB flash, INMP441. These are short functional tests, not long-term
reliability or recognition-accuracy benchmarks.

## Results

| Check | Result |
| --- | --- |
| Host tests | 24/24 groups covering audio/WAV, session logic, debounce, file failures and JSON. |
| Generator self-test | 7/7, including busy admission, queue timeout, invalid DATA, insufficient space and recovery. |
| Microphone/storage | 10/10 local recordings: 80,000 samples, 160,044 B each, no reported DMA loss. |
| Upload integrity | Three generator and three microphone uploads completed; generator PCM matched sample by sample. |
| HTTP faults | 10/10 returns to idle, six expected response/upload errors. All nine complete WAVs matched; one upload was deliberately interrupted. |
| Wi-Fi recovery | Upload succeeded, timed out with the ESP32 station stopped, then succeeded after reconnecting; all three WAVs were complete. |
| Busy button | Extra presses during recording/upload left no pending requests; a fresh press after READY worked. |
| Real API/LCD | Six speech requests: HTTP 200 without transport/recording errors. Acceptance/rejection shown; listening copy at 16× confirmed clear. |
| SCORE | 4/4: accepted, rejected, absent and negative score. Readability of the new row remains a manual check. |

Key measurements:

- **Preparation:** 11.56–21.57 ms for LittleFS over ten microphone recordings;
  SPIFFS previously took up to about 14.6 s. Excludes drawing PREPARING.
- **Writes:** 170–210 ms maximum per call handling up to 8 KiB in that local
  series; observed queue depth reached 2/8 without dropping PCM.
- **Wi-Fi + microphone:** a three-recording series left at least 156,956 B
  free heap and 1780 B recorder stack, from an 8192 B stack allocation.
- **TCP cleanup:** after six HTTP/1.1 uploads and 130 s idle, heap recovered
  from 176,236 to 177,548 B. The startup task stayed alive throughout.
  This matches temporary TCP resource retention, with no lasting loss in that run.

## First boot and self-test

From the `ttgo-speaker` directory, with ESP-IDF active:

```bash
cmake -S . -B build-self-test -G Ninja -DIDF_TARGET=esp32 \
  -DSDKCONFIG="$PWD/build-self-test/sdkconfig" \
  '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.self-test.defaults'
cmake --build build-self-test --parallel 4
ESPPORT=/dev/ttyACM0 cmake --build build-self-test --target flash
python tools/capture_uart.py --reset --seconds 120 \
  --log build-self-test/uart.log \
  --until 'SELF-TEST: 7/7' --expect 'SELF-TEST: 7/7' \
  --forbid 'Self-test failed:' --forbid 'Guru Meditation'
```

This profile **formats the audio partition if mounting fails**. The space test
creates/removes its own filler file and checks that rejection preserves the
previous WAV. Expected errors are part of the test. For normal use, flash the
README's microphone profile, which disables self-tests and automatic formatting.

## Network checks

```bash
python tools/receive_wav.py --port 8001 --output build-received \
  --scenarios tests/hardware/http_scenarios.json
```

Use a separate diagnostic build: generator source, pipeline self-test off,
record-on-boot enabled, count 10, API URL set to the receiver's LAN address.
Restart the receiver for each series; scenarios repeat after the last request.

The [HTTP fixtures](../tests/hardware/http_scenarios.json) cover fragmentation,
503, malformed/oversized/truncated replies, delayed headers, disconnects and
recovery. [SCORE fixtures](../tests/hardware/score_scenarios.json) use count 4.
Their `TEST LCD ONLY` acceptance is a fixture, not a model result.

Additional [Kconfig](../main/Kconfig.projbuild) controls:
`TTGO_BOOT_WIFI_CYCLE` stops Wi-Fi for recording 2 and restarts it before 3;
`TTGO_BOOT_IDLE_CHECK_MS=130000` measures heap recovery with receiver `--http11`.

Restore the microphone profile, real API and disabled boot recordings afterward.
Check counters and expected errors: “returned to idle” alone does not mean
success. Credentials, recordings and build logs stay local and ignored by Git.
