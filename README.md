# Speaker Recognition & Voice Authentication

**Master's thesis · Bartłomiej Bogusz · AGH University of Krakow · 2025**

An end-to-end voice authentication project: ESP32 audio capture, a recognition API with browser interfaces, and speaker embedding experiments. The ESP32 records speech and displays the result; neural inference runs on the server.

[Device setup](ttgo-speaker/README.md) · [API and web setup](speaker-auth/README.md#local-setup) · [Model research](speaker-id/README.md) · [Architecture](#system-architecture)

## Repository map

| Component | Purpose | Documentation |
| --- | --- | --- |
| **speaker-auth** | FastAPI service, SQLite voiceprints, Streamlit user/admin panels, bundled model | [README](speaker-auth/README.md) · [Run locally](speaker-auth/README.md#local-setup) |
| **speaker-id** | Feature preparation, embedding models, triplet-loss training, historical evaluation | [README](speaker-id/README.md) · [Results](speaker-id/README.md#results-and-operating-points) |
| **ttgo-speaker** | ESP-IDF/FreeRTOS firmware: INMP441 capture, LittleFS WAV storage, Wi-Fi upload and LCD result | [README](ttgo-speaker/README.md) · [Architecture](ttgo-speaker/docs/ARCHITECTURE.md) · [Device tests](ttgo-speaker/docs/HARDWARE_TESTS.md) |

Each component has its own build environment. Start the API and browser panels
from `speaker-auth`; build firmware from `ttgo-speaker`. For device access,
the API must listen on its LAN interface, e.g. `--host 0.0.0.0`.

## System architecture

### Model development · speaker-id

```mermaid
%%{init: {"flowchart": {"curve": "linear", "nodeSpacing": 35, "rankSpacing": 35, "wrappingWidth": 300}, "themeVariables": {"fontFamily": "Arial, sans-serif", "fontSize": "16px"}}}%%
flowchart LR
    Data["SPEECH DATA<br/>LibriSpeech + MUSAN<br/>Features and augmentation"]
    Research["MODEL EXPERIMENTS<br/>Bi-LSTM / convolutional encoder<br/>Triplet loss · EER / DET"]
    Checkpoint["SELECTED CHECKPOINT<br/>Bi-LSTM · 3.5 MB"]
    Data --> Research --> Checkpoint

    classDef research fill:#f5f3ff,stroke:#8b5cf6,color:#4c1d95,stroke-width:1.5px
    classDef model fill:#0f766e,stroke:#115e59,color:#ffffff,stroke-width:2px
    class Data,Research research
    class Checkpoint model
```

### Application runtime · speaker-auth + ttgo-speaker

```mermaid
%%{init: {"flowchart": {"curve": "linear", "nodeSpacing": 45, "rankSpacing": 35, "wrappingWidth": 340}, "themeVariables": {"fontFamily": "Arial, sans-serif", "fontSize": "16px"}}}%%
flowchart TB
    Input["AUDIO CLIENTS<br/>Browser microphone · WAV / FLAC · PCM"]
    Device["ESP32 · ESP-IDF / FreeRTOS<br/>INMP441 → 5 s WAV<br/>LittleFS · HTTP upload"]
    Audio["FASTAPI · SHARED AUDIO PIPELINE<br/>16 kHz mono · Silero VAD · 40 log-mel<br/>300-frame windows · step 120"]
    Encoder["SPEAKER ENCODER<br/>Bi-LSTM default / optional ECAPA-inspired TDNN<br/>Mean 256-D recording embedding"]
    Enroll["ENROLLMENT<br/>Average three recordings<br/>Store reference voiceprint"]
    Identify["IDENTIFICATION<br/>1:N cosine · configurable threshold<br/>Match user or reject"]
    DB[("SQLite<br/>Users + reference voiceprints")]
    Result["RESULT<br/>Browser UI / ESP32 LCD<br/>Decision + similarity score"]

    Input --> Audio --> Encoder
    Device --> Audio
    Encoder --> Enroll
    Encoder --> Identify
    Enroll --> DB
    DB --> Identify
    Identify --> Result

    classDef client fill:#eff6ff,stroke:#3b82f6,color:#1e3a8a,stroke-width:1.5px
    classDef process fill:#f0fdfa,stroke:#0d9488,color:#134e4a,stroke-width:1.5px
    classDef model fill:#0f766e,stroke:#115e59,color:#ffffff,stroke-width:2px
    classDef decision fill:#fffbeb,stroke:#d97706,color:#78350f,stroke-width:1.5px
    classDef storage fill:#f8fafc,stroke:#64748b,color:#0f172a,stroke-width:1.5px
    class Input,Device,Result client
    class Audio,Enroll process
    class Encoder model
    class Identify decision
    class DB storage
```

The selected checkpoint is loaded once by the API; enrollment and identification share the same encoder. A separate Streamlit administrator panel lists/deletes users through API-key-protected routes. The ESP32 uses the same upload endpoint as the browser and shows the returned decision and best score.

## Application demonstration

<table>
  <tr><th>Unknown speaker · rejected</th><th>Enrolled speaker · recognized</th></tr>
  <tr>
    <td><img src="speaker-auth/docs/images/recording-rejected.png" width="440" alt="Historical microphone identification example: speaker rejected"/></td>
    <td><img src="speaker-auth/docs/images/recording-accepted.png" width="440" alt="Historical microphone identification example: speaker recognized"/></td>
  </tr>
</table>

*Original thesis screenshots. The current UI uses Streamlit's native recorder. The application was tested locally under Python 3.12.*

The approximately **3.5 MB serving checkpoint is included**, trained by the author from random initialization and distributed under MIT. No retraining or separate speaker-model acquisition is needed to try the browser demo. Follow the [Python 3.12 setup](speaker-auth/README.md#local-setup) for dependencies, configuration, and the initial VAD download.

## Experimental results

Historical LibriSpeech test EER from the thesis/presentation; **lower is better**:

```mermaid
%%{init: {"xyChart": {"width": 900, "height": 460}, "themeVariables": {"xyChart": {"plotColorPalette": "#0f766e"}}}}%%
xychart-beta horizontal
    title "Historical test EER by model and acoustic features"
    x-axis ["ECAPA* / log-mel 40", "Bi-LSTM / log-mel 40", "ECAPA* / MFCC 40", "Bi-LSTM / MFCC 40", "ECAPA* / MFCC 120", "Bi-LSTM / MFCC 120"]
    y-axis "Equal error rate (%)" 0 --> 3.5
    bar [1.95, 2.61, 2.44, 2.96, 2.20, 3.02]
```

| Acoustic input | ECAPA-TDNN-inspired | Bi-LSTM + attention |
| --- | ---: | ---: |
| **40 log-mel bands** | **1.95%** | **2.61%** |
| 40 MFCC coefficients | 2.44% | 2.96% |
| 40 MFCC + delta + delta-delta | 2.20% | 3.02% |

The convolutional model is labeled “ECAPA-TDNN” in the thesis; the source is an SE residual/attentive-pooling variant without canonical Res2Net or multi-layer feature aggregation. The compact Bi-LSTM is the bundled serving default; the API also supports a locally supplied ECAPA checkpoint. Reported model sizes are about 3.5 MB versus 28 MB; they do not measure execution latency.

EER is a **pairwise** operating point, not identification accuracy. These figures describe the completed thesis experiments. [Original DET plots and research scope](speaker-id/README.md#results-and-operating-points).

## Project status

Completed master's thesis research with a local Python 3.12 demonstration app
and a tested ESP-IDF reimplementation of the device firmware. Firmware checks
include 24 host test groups and on-device storage, HTTP and Wi-Fi recovery tests.
See [recorded results](ttgo-speaker/docs/HARDWARE_TESTS.md).

The repository includes one trained serving checkpoint; datasets, recordings,
caches and raw logs are not bundled. Firmware was imported with its original
history and is now maintained here as ordinary files. Replay, voice-cloning
and liveness protection are outside the demo's scope.

## License and credits

Original source, including firmware, documentation/figures, and the bundled
serving checkpoint are under [MIT](LICENSE). External dependencies retain their
own licenses. Silero VAD is downloaded separately; ESP-IDF components are resolved
at build time. [Firmware dependency notices](ttgo-speaker/docs/THIRD_PARTY.md).

Datasets used in the thesis experiments (recordings are not redistributed):

- **[LibriSpeech](https://openslr.org/12)** — Vassil Panayotov, Guoguo Chen, Daniel Povey, Sanjeev Khudanpur; [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
- **[MUSAN](https://openslr.org/17)** — David Snyder, Guoguo Chen, Daniel Povey; [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/), with individual-recording notices retained by the corpus.

**Thesis:** *Access control system using artificial intelligence algorithms*, Bartłomiej Bogusz, AGH University of Krakow, 2025.

Original UI screenshots: thesis Figures 22, 26–27 (pp. 47, 52–53); DET plots: Table 3 (pp. 43–44); result tables: defense slide 11. Mermaid diagrams describe the source architecture. Full PDFs and third-party hardware illustrations are not included.
