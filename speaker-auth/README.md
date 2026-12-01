# Speaker Authentication Demo

**Three recordings to enroll. One recording to identify.**

FastAPI · PyTorch · SQLite · Streamlit

A master's thesis application that identifies speakers from microphone recordings, WAV/FLAC uploads, or raw PCM. Includes enrollment, identification with rejection, and an API-key-protected administrator panel. The trained Bi-LSTM checkpoint is bundled; no retraining is needed.

[Project overview](../README.md) · [speaker-id README](../speaker-id/README.md) · [Run locally](#local-setup) · [Architecture](docs/ARCHITECTURE.md)

## Application gallery

<table>
  <tr><th>Unknown speaker · rejected</th><th>Enrolled speaker · recognized</th></tr>
  <tr>
    <td><img src="docs/images/recording-rejected.png" width="430" alt="Historical microphone identification attempt: speaker rejected"/></td>
    <td><img src="docs/images/recording-accepted.png" width="430" alt="Historical microphone identification attempt: speaker recognized"/></td>
  </tr>
</table>

*Thesis screenshots; the current UI uses Streamlit's native recorder.*

## Shared audio pipeline

```mermaid
flowchart LR
    Audio["Audio · 16 kHz mono"] --> VAD["Silero VAD<br/>At least 3 s of speech"]
    VAD --> Features["40 log-mel bands"]
    Features --> Model["Bi-LSTM<br/>256-D embedding"]
    Model --> Match["Cosine similarity<br/>Match or reject"]
    DB[("Enrolled voiceprints")] --> Match
```

Enrollment averages three recording embeddings. Identification accepts the best enrolled match at cosine similarity ≥ 0.54 by default. Inference runs on the server.

## Local setup

Requires **Python 3.12** and internet access for installation and the first VAD download. A CPU is sufficient. [Python installation and setup notes](docs/SETUP.md).

From this directory, first-time setup and API startup:

```bash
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

## Configuration

Copy [.env.example](.env.example) to `.env`, edit it, and load it with the commands above. **Neither file is loaded automatically.** Restart affected processes after changing settings.

| Variable | Default / purpose |
| --- | --- |
| `API_URL` | `http://localhost:8000` — UI connection |
| `DATABASE_URL` | `sqlite:///./speaker.db` — local storage |
| `ADMIN_API_KEY` | Empty disables administration |
| `AUTH_THRESHOLD` | `0.54` — acceptance threshold |
| `MODEL_PATH` | Bundled checkpoint; override only to use compatible weights |

## API

Interactive documentation: **http://localhost:8000/docs**. Routes cover `/register`, `/authenticate`, `/authenticate/pcm`, and `/admin/users`. [Request formats and architecture](docs/ARCHITECTURE.md#api).

## Project status

Completed thesis demo, tested locally under Python 3.12. This demo has no replay or liveness protection. [MIT license](../LICENSE) · [Bundled model](pretrained-models/README.md).
