# Application architecture

[Application overview and setup](../README.md) · [Firmware architecture](../../ttgo-speaker/docs/ARCHITECTURE.md) · [System overview](../../README.md)

## Audio pipeline

Shared processing for uploaded files, microphone recordings, and PCM input.

```mermaid
%%{init: {"flowchart": {"nodeSpacing": 24, "rankSpacing": 28, "padding": 10, "wrappingWidth": 340, "subGraphTitleMargin": {"top": 8, "bottom": 12}}}}%%
flowchart TB
    Audio["WAV / FLAC<br/>or PCM converted to WAV"] --> Prepare["Decode to mono · resample to 16 kHz<br/>Silero VAD: keep speech segments"]
    Prepare --> Duration{"Speech ≥ 3 seconds?"}
    Duration -->|"No"| Error["Reject short audio"]
    Duration -->|"Yes"| Mel["40 log-mel bands<br/>FFT 400 · hop 160 · normalize per feature"]
    Mel --> Windows["Overlapping windows<br/>N × 300 × 40 · step: 120 frames"]
    Windows --> Model["Selected encoder: Bi-LSTM or ECAPA-inspired TDNN<br/>N × 256 embeddings"]
    Model --> Average["Average over windows<br/>One 256-D recording embedding"]
    classDef process fill:#ecfdf5,stroke:#059669,color:#064e3b
    classDef decision fill:#fffbeb,stroke:#d97706,color:#78350f
    class Audio,Prepare,Mel,Windows,Model,Average process
    class Duration,Error decision
```

## Enrollment

The API loads one encoder at startup, selected by `MODEL_ARCHITECTURE` and
`MODEL_PATH`. Both enrollment and identification use that same model instance,
feature extraction, 300-frame windows and averaging policy. `lstm` preserves
the original default. `ecapa_tdnn` uses the architecture from the training
project with the same layer names, allowing strict loading of its checkpoint.
The locally supplied log-mel ECAPA checkpoint has 40 input features and
256 output features; no additional inference dependency is required.

Use a separate database for each architecture/checkpoint and enroll users
again after changing weights. The schema stores vectors without model
provenance, so selecting a checkpoint does not convert or validate old
voiceprints. Both supported encoders output 256-D vectors, but those vectors
belong to different learned spaces. Threshold calibration is also separate
from selecting a new checkpoint. The API's serving windows remain 300 frames,
independent of the training project's evaluation settings.

Average three recording embeddings and save the user/voiceprint in one transaction.

```mermaid
%%{init: {"sequence": {"actorMargin": 35, "messageMargin": 25}}}%%
sequenceDiagram
    actor Client as Browser / Streamlit
    participant API as FastAPI /register
    participant Encoder as Audio pipeline
    participant DB as SQLite
    Client->>API: Name + three recordings
    loop Each recording
        API->>Encoder: Extract speaker embedding
        Encoder-->>API: 256-D vector
    end
    API->>API: Average three vectors
    API->>DB: Save user + voiceprint<br/>One transaction
    DB-->>API: Commit
    API-->>Client: Registration result
```

## Identification and rejection

Compare the query against enrolled voiceprints. `AUTH_THRESHOLD` controls
acceptance; the default is 0.54.

```mermaid
%%{init: {"flowchart": {"nodeSpacing": 24, "rankSpacing": 28, "padding": 10, "wrappingWidth": 340, "subGraphTitleMargin": {"top": 8, "bottom": 12}}}}%%
flowchart TB
    Query["Query recording"] --> Encoder["Shared audio pipeline"]
    Encoder --> Score["Cosine similarity<br/>against each enrolled voiceprint"]
    DB[("User IDs + voiceprints")] --> Score
    Score --> Best{"Best score ≥ configured threshold?"}
    Best -->|"Yes"| Match["Return matched username"]
    Best -->|"No or empty database"| Reject["Return no match"]
    Match --> Response["JSON result + similarity scores"]
    Reject --> Response
    classDef process fill:#ecfdf5,stroke:#059669,color:#064e3b
    classDef decision fill:#fffbeb,stroke:#d97706,color:#78350f
    class Query,Encoder,Score,DB,Match,Reject,Response process
    class Best decision
```

## Persistence

One stored voiceprint per enrolled user; records are joined by user ID.

```mermaid
erDiagram
    USERS ||--o| EMBEDDINGS : "has one enrolled voiceprint"
    USERS {
        integer id PK
        string username UK
        datetime created_at
    }
    EMBEDDINGS {
        integer id PK
        integer user_id FK, UK
        blob vector
        datetime created_at
    }
```

## API

| Method | Path | Input |
| --- | --- | --- |
| POST | `/register` | Form field `name` and three files: `file1`, `file2`, `file3` |
| POST | `/authenticate` | Multipart field `file` containing WAV or FLAC |
| POST | `/authenticate/pcm` | Raw PCM body; defaults: 16000 Hz, mono, 2 bytes/sample |
| GET | `/admin/users` | `X-Admin-Key` header |
| DELETE | `/admin/users/{user_id}` | `X-Admin-Key` header |

Audio uploads are limited to 10 MiB per recording. PCM input is 16 kHz, mono, signed 16-bit. Administrator routes require `X-Admin-Key`.

## ESP32 integration

The device sends a five-second, 16 kHz mono PCM16 WAV to `/authenticate` using
multipart field `file`. A successful request returns HTTP 200, including when
no enrolled user is accepted:

```json
{"authenticated":false,"matched_user":null,"similarities":[{"user_id":1,"username":"demo","similarity":0.53}]}
```

For acceptance, `authenticated` is `true` and `matched_user` contains the
username. The firmware uses that boolean for its decision and the maximum
similarity for SCORE, without applying a local threshold. Audio-processing
failures, including insufficient speech, return HTTP 400. For the known
insufficient-speech reply, the device shows MORE SPEECH NEEDED without SCORE;
the model has not run. Other failures show a red error screen. A valid
comparison below the acceptance threshold instead returns HTTP 200 and
NO SPEAKER MATCH with the best score.

The API returns scores for every enrolled user; the device accepts at most
4096 response bytes and a matched name of at most 128 UTF-8 bytes. These
are firmware limits, not API limits: large user lists or long multibyte names
can exceed them. See the [firmware protocol and display](../../ttgo-speaker/docs/ARCHITECTURE.md#api-and-lcd)
and [LAN setup](../README.md#connect-the-esp32).
