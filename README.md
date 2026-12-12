# TTGO Speaker — ESP32 Voice Authentication

**C · ESP-IDF · FreeRTOS · I2S DMA · LittleFS · CMake**

An embedded voice authentication client for the **TTGO T-Display and INMP441**.
Press a button to record five seconds of speech; the ESP32 saves a WAV, uploads
it over Wi-Fi, and displays the server's decision and similarity score.
Speaker inference runs on the server.

The firmware reimplements my master's thesis Arduino/PlatformIO prototype
using native ESP-IDF drivers. This monorepo also contains the recognition API,
browser panels, and the original model experiments.

**Start with the firmware:** [Setup and source](ttgo-speaker/README.md) · [Task diagrams and architecture](ttgo-speaker/docs/ARCHITECTURE.md) · [Test results](ttgo-speaker/docs/HARDWARE_TESTS.md)

## Embedded design

- **Two FreeRTOS tasks:** audio capture produces PCM blocks; the recorder owns
  the file, upload and LCD. A bounded queue transfers data, notifications signal
  work, and atomic request admission rejects button presses while busy.
- **Streaming audio:** I2S DMA, 24-bit to PCM16 conversion and buffered LittleFS
  writes. The five-second, 16 kHz mono WAV is 160,044 bytes; it is never held
  entirely in RAM.
- **Device integration:** interrupt-driven button, event-driven Wi-Fi,
  multipart HTTP upload and ST7789 display. Capture, storage and network
  failures return the device to READY.
- **Verification:** 24 host test groups plus on-device recording, upload
  integrity, HTTP faults and Wi-Fi recovery checks. See the
  [measurements and test scope](ttgo-speaker/docs/HARDWARE_TESTS.md).

## Repository map

| Component | Purpose | Documentation |
| --- | --- | --- |
| **[ttgo-speaker](ttgo-speaker/)** | ESP-IDF/FreeRTOS firmware; primary embedded project | [Build and run](ttgo-speaker/README.md#build-and-run) · [Architecture](ttgo-speaker/docs/ARCHITECTURE.md) |
| [speaker-auth](speaker-auth/) | FastAPI recognition service, SQLite voiceprints, Streamlit user/admin panels | [Setup](speaker-auth/README.md#local-setup) · [API architecture](speaker-auth/docs/ARCHITECTURE.md) |
| [speaker-id](speaker-id/) | Speaker embedding models, triplet-loss training and historical evaluation | [Research and results](speaker-id/README.md) |

## System architecture

```mermaid
flowchart LR
    Mic["INMP441"] --> Device["TTGO Speaker<br/>ESP-IDF / FreeRTOS<br/>Capture → LittleFS WAV"]
    Device -->|"POST /authenticate"| API["FastAPI<br/>Speech detection + speaker encoder"]
    DB[("SQLite voiceprints")] --> API
    API -->|"Decision + scores"| LCD["TTGO LCD"]
    Browser["Browser enrollment<br/>Three recordings per user"] -->|"POST /register"| API
    API -->|"Store reference embedding"| DB
```

The API uses the same loaded encoder and audio pipeline for enrollment and
identification: 16 kHz mono, Silero VAD, 40 log-mel bands and 256-D embeddings.
It compares a query against enrolled users using cosine similarity and a
configurable acceptance threshold. The ESP32 displays that decision without
applying its own threshold; SCORE is a similarity, not a probability.

## Run the complete system

1. Follow the [API and browser setup](speaker-auth/README.md#local-setup).
   Enroll a user with three speech recordings. A trained Bi-LSTM checkpoint is
   bundled; no model training is required.
2. [Expose the API to the ESP32](speaker-auth/README.md#connect-the-esp32) on
   the LAN. Keep the same checkpoint and database for enrollment and device
   requests.
3. Follow the [firmware setup](ttgo-speaker/README.md#build-and-run): connect
   the microphone, set local Wi-Fi/API configuration, build with CMake and flash.

Each component has its own environment: **ESP-IDF v6.1** for firmware,
**Python 3.12** for the API/browser demo. Host tests and a paced audio generator
also allow firmware development without a microphone.

## Research and scope

The completed thesis compared Bi-LSTM and ECAPA-TDNN-inspired encoders on
LibriSpeech. [Historical EER results and DET plots](speaker-id/README.md#results-and-operating-points)
belong to those experiments; they do not measure device identification accuracy.
The API defaults to the bundled Bi-LSTM and supports a locally supplied ECAPA
checkpoint with a separate voiceprint database.

Firmware is maintained here as ordinary files with its original Git history.
Transport currently uses HTTP on a LAN. Recognition accuracy and long-term
device reliability have not been benchmarked; replay and liveness protection
are outside this demo's scope. Datasets, recordings and private configuration
are not bundled.

## License and credits

Original source, documentation/figures and the bundled serving checkpoint are
under [MIT](LICENSE). External dependencies retain their own licenses; see
[firmware notices](ttgo-speaker/docs/THIRD_PARTY.md) and
[checkpoint details](speaker-auth/pretrained-models/README.md).

Datasets used in the thesis experiments (recordings are not redistributed):

- **[LibriSpeech](https://openslr.org/12)** — Vassil Panayotov, Guoguo Chen, Daniel Povey, Sanjeev Khudanpur; [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- **[MUSAN](https://openslr.org/17)** — David Snyder, Guoguo Chen, Daniel Povey; [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), with individual-recording notices retained by the corpus.

**Master's thesis:** *Access control system using artificial intelligence algorithms*,
Bartłomiej Bogusz, AGH University of Krakow, 2025.
Historical UI screenshots in the API documentation: thesis Figures 22, 26–27
(pp. 47, 52–53); research DET plots: Table 3 (pp. 43–44); result tables: defense
slide 11. Full PDFs and third-party hardware illustrations are not included.
