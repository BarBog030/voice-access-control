# TTGO Speaker

An ESP32 voice authentication client built with **C, ESP-IDF and FreeRTOS**.
Press a button to record five seconds of speech. The device saves a WAV,
uploads it to a speaker recognition API, and displays the decision and score.
Inference runs on the server.

This project reimplements the Arduino/PlatformIO prototype from my master's
thesis using native ESP-IDF drivers and an explicit producer/consumer design.

- **Audio:** I2S DMA capture, PCM16 conversion and buffered LittleFS storage.
- **Concurrency:** two audio/session tasks, a bounded PCM queue and an
  independent, lower-priority UI task; one session at a time.
- **Integration:** event-driven Wi-Fi, streaming HTTP multipart upload and a
  native ST7789 display driver.
- **UI:** dark theme, live amplitude bars, recording/upload progress, an animated
  server-wait screen and a result card with username and similarity score.

[System overview](../README.md) · [Backend setup](../speaker-auth/README.md#local-setup) · [Architecture](docs/ARCHITECTURE.md) · [Hardware tests](docs/HARDWARE_TESTS.md) · [Dependencies](docs/THIRD_PARTY.md)

## Display

<table>
  <tr><th>Ready</th><th>Recording</th></tr>
  <tr>
    <td><a href="docs/images/ui/ready.png"><img src="docs/images/ui/ready.png" width="360" alt="Ready screen inviting the user to press the recording button"/></a></td>
    <td><a href="docs/images/ui/recording.png"><img src="docs/images/ui/recording.png" width="360" alt="Recording screen with live amplitude and elapsed audio duration"/></a></td>
  </tr>
  <tr><th>Recognized</th><th>No match</th></tr>
  <tr>
    <td><a href="docs/images/ui/accepted.png"><img src="docs/images/ui/accepted.png" width="360" alt="Recognized user and an example similarity score"/></a></td>
    <td><a href="docs/images/ui/rejected.png"><img src="docs/images/ui/rejected.png" width="360" alt="Completed comparison without a match, with its similarity score"/></a></td>
  </tr>
</table>

*Firmware renderer previews with illustrative data.
[All states, including upload, speech retry and errors](docs/UI.md).*

## Hardware

Classic **TTGO T-Display**, ESP32-D0WDQ6-V3, 4 MB flash, built-in 240 × 135 LCD
and recording button on GPIO35. Audio comes from an **INMP441** microphone:

| Microphone pin | Connection |
| --- | --- |
| VDD / GND | 3.3 V / GND |
| SCK / WS / SD | GPIO32 / GPIO25 / GPIO33 |
| L/R | GND, selecting the left I2S slot |

## Build and run

Tested with **ESP-IDF v6.1**, target `esp32`.
[Install the SDK and its tools](https://docs.espressif.com/projects/esp-idf/en/v6.1/esp32/get-started/index.html)
before using the Bash commands below; adjust the SDK path and serial port for
your machine. The Component Manager resolves pinned cJSON and LittleFS
dependencies during CMake configuration.

From the monorepo root, enter the firmware directory:

```bash
cd ttgo-speaker
source ~/esp/esp-idf-v6.1/export.sh  # Adjust to your SDK location.
cp sdkconfig.local.defaults.example sdkconfig.local.defaults
```

Edit the local file: set the 2.4 GHz Wi-Fi credentials and a reachable API URL,
such as `http://YOUR_SERVER_IP:8000/authenticate`. The file is ignored by Git.
First [start the backend and enroll a user](../speaker-auth/README.md#local-setup),
then [enable LAN access](../speaker-auth/README.md#connect-the-esp32).
An empty API URL enables local recording only.

On an unformatted board, first run the [storage self-test](docs/HARDWARE_TESTS.md#first-boot-and-self-test).
Then build and flash the microphone profile:

```bash
cmake -S . -B build-device -G Ninja -DIDF_TARGET=esp32 \
  -DSDKCONFIG="$PWD/build-device/sdkconfig" \
  '-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.microphone.defaults;sdkconfig.local.defaults'
cmake --build build-device --parallel 4
ESPPORT=/dev/ttyACM0 cmake --build build-device --target flash
```

Press and release GPIO35 when the idle screen shows PRESS BUTTON TO START.
Requests made during a session are discarded. Speak during the capture; the API
requires at least three seconds of speech after VAD. The result remains visible for four seconds
by default (`TTGO_RESULT_HOLD_MS`). SCORE is the best similarity returned by
the API, not a percentage of confidence.

`NO SPEAKER MATCH` with SCORE is a completed comparison below the server's
threshold. `MORE SPEECH NEEDED` means VAD kept too little speech for inference;
record the full five seconds without long pauses. No score exists in that case.
Red errors identify Wi-Fi, server/HTTP or response failures separately.

For an existing build, change options with
`cmake --build build-device --target menuconfig`. Defaults initialise new
configurations; they do not overwrite an existing `sdkconfig`.
Without the microphone profile, the default source is a paced test generator.

## Verification

From `ttgo-speaker`, after configuring the firmware once to fetch dependencies,
run the host tests:

```bash
cmake -S tests/host -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-host --parallel 4
ctest --test-dir build-host --output-on-failure
```

**25 host test groups** cover audio conversion, WAV output, session logic,
button debounce, file failures, response parsing and UI rendering. Device tests
also covered complete WAV uploads, HTTP faults, insufficient storage, Wi-Fi
recovery and button presses during recording/upload. [Results and reproduction steps](docs/HARDWARE_TESTS.md).

The current transport is HTTP on a LAN. Recognition accuracy and long-term
reliability have not been benchmarked.
