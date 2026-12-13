# Speaker Authentication Demo

**Three recordings to enroll. One recording to identify.**

FastAPI · PyTorch · SQLite · Streamlit

An application that identifies speakers from microphone recordings, WAV/FLAC uploads, or raw PCM. Includes enrollment, identification with rejection, and an API-key-protected administrator panel. The trained Bi-LSTM checkpoint is bundled; no retraining is needed.

[Project overview](../README.md) · [ESP32 firmware](../ttgo-speaker/README.md) · [speaker-id README](../speaker-id/README.md) · [Run locally](#local-setup) · [Architecture](docs/ARCHITECTURE.md)

## Application gallery

<table>
  <tr><th>Unknown speaker · rejected</th><th>Enrolled speaker · recognized</th></tr>
  <tr>
    <td><img src="docs/images/recording-rejected.png" width="430" alt="Historical microphone identification attempt: speaker rejected"/></td>
    <td><img src="docs/images/recording-accepted.png" width="430" alt="Historical microphone identification attempt: speaker recognized"/></td>
  </tr>
</table>

*Screenshots from an earlier application version; the current UI uses Streamlit's native recorder.*

## Shared audio pipeline

```mermaid
flowchart LR
    Audio["Audio · 16 kHz mono"] --> VAD["Silero VAD<br/>At least 3 s of speech"]
    VAD --> Features["40 log-mel bands"]
    Features --> Model["Selected encoder<br/>Bi-LSTM / ECAPA-inspired TDNN<br/>256-D embedding"]
    Model --> Match["Cosine similarity<br/>Match or reject"]
    DB[("Enrolled voiceprints")] --> Match
```

Enrollment averages three recording embeddings. Identification accepts the best enrolled match at cosine similarity ≥ 0.54 by default. Inference runs on the server.

## Local setup

Requires **Python 3.12** and internet access for installation and the first VAD download. A CPU is sufficient. [Python installation and setup notes](docs/SETUP.md).

From the monorepo root, enter the API directory for first-time setup and startup:

```bash
cd speaker-auth
python3.12 -m venv .venv
source .venv/bin/activate
python -m pip install torch==2.7.0 torchaudio==2.7.0 \
  --index-url https://download.pytorch.org/whl/cpu
python -m pip install -r requirements.txt
cp .env.example .env
# Edit .env before loading it.
set -a
source .env
set +a
python -m app.create_db
python -m uvicorn app.main:app --host 127.0.0.1 --port 8000
```

In a second terminal, from the same directory:

```bash
source .venv/bin/activate
set -a
source .env
set +a
python -m streamlit run frontend/frontend.py --server.address 127.0.0.1 --server.port 8501
```

Open **http://localhost:8501**. Enroll with three recordings, then identify using a new one. Record **5–8 seconds** of speech and press Stop.

For administration, set `ADMIN_API_KEY` before starting the API. In a third terminal, activate the environment and load `.env` as above, then run:

```bash
python -m streamlit run frontend/admin_panel.py --server.address 127.0.0.1 --server.port 8502
```

Open **http://localhost:8502** and enter the key to list or delete users. On subsequent starts, reuse the existing environment/database and load configuration before launching the required processes.

### Connect the ESP32

After browser enrollment, stop the loopback-only API process and restart it
from this directory with the same environment, checkpoint and database:

```bash
python -m uvicorn app.main:app --host 0.0.0.0 --port 8000
```

Keep the virtual environment active and `.env` loaded in that terminal. Use
`http://YOUR_SERVER_LAN_IP:8000/authenticate` in the
[firmware configuration](../ttgo-speaker/README.md#build-and-run), with the
ESP32 on a network that can reach the server. `0.0.0.0` is a listening address;
`localhost` on the device refers to the ESP32 itself. The browser panels can
keep their loopback addresses and `API_URL=http://localhost:8000`.

The device identifies existing users; enrollment is done through the browser
or `/register`. Record speech during the five-second capture: the API requires
at least three seconds of speech after VAD. [Device response contract](docs/ARCHITECTURE.md#esp32-integration).

## Configuration

Copy [.env.example](.env.example) to `.env`, edit it, and load it with the commands above. **Neither file is loaded automatically.** Restart affected processes after changing settings.

| Variable | Default / purpose |
| --- | --- |
| `API_URL` | `http://localhost:8000` — UI connection |
| `DATABASE_URL` | `sqlite:///./speaker.db` — local storage |
| `ADMIN_API_KEY` | Empty disables administration |
| `AUTH_THRESHOLD` | `0.54` — acceptance threshold |
| `MODEL_ARCHITECTURE` | `lstm` (default) or `ecapa_tdnn` |
| `MODEL_PATH` | Checkpoint matching the selected architecture; defaults to the bundled LSTM |

### Use a locally supplied ECAPA checkpoint

The API also supports the encoder from [speaker-id/ecapa_tdnn.py](../speaker-id/ecapa_tdnn.py),
adapted in [model_ecapa_tdnn.py](app/ml/model_ecapa_tdnn.py). It uses the same
40-band log-mel preprocessing and 300-frame serving windows as the LSTM API.
Choose both the architecture and its matching weights in your existing `.env`:

```bash
MODEL_ARCHITECTURE=ecapa_tdnn
MODEL_PATH=/absolute/path/to/speaker-auth/pretrained-models/logmel-30000-ecapa-tdnn.pt
DATABASE_URL=sqlite:///./speaker-ecapa.db
API_URL=http://127.0.0.1:8000
```

Keep your existing `ADMIN_API_KEY`. Load `.env` in each terminal, create the
tables with `python -m app.create_db`, then start the API and both Streamlit
processes using the commands above. For device access, follow
[Connect the ESP32](#connect-the-esp32).

Enroll users again in the separate database. A voiceprint produced by LSTM
cannot be compared meaningfully with an ECAPA query, even though both have
256 components. Retain the original database for the original checkpoint.
The default threshold 0.54 is an initial application setting, not a threshold
calibrated for every checkpoint. Changing weights requires restarting the API;
registration and identification then share that same loaded model.

## API

Interactive documentation: **http://localhost:8000/docs**. Routes cover `/register`, `/authenticate`, `/authenticate/pcm`, and `/admin/users`. [Request formats and architecture](docs/ARCHITECTURE.md#api).

## Project status

Working demo, tested locally under Python 3.12. This demo has no replay or liveness protection. [MIT license](../LICENSE) · [Bundled model](pretrained-models/README.md).
