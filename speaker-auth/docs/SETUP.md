# Setup notes

Follow the [quick start](../README.md#local-setup) from the `speaker-auth` directory. Python 3.12 and CPU-only PyTorch are sufficient; the trained speaker model is included.

## Install Python 3.12

Using [uv](https://docs.astral.sh/uv/guides/install-python/) on Linux/Bash:

```bash
curl -LsSf https://astral.sh/uv/install.sh | sh
export PATH="$HOME/.local/bin:$PATH"
uv python install 3.12
```

Then use the environment and startup commands in the README.

## Administrator key

Generate a key and save it as `ADMIN_API_KEY` in your local `.env` before starting the API:

```bash
python -c 'import secrets; print(secrets.token_urlsafe(32))'
```

Load `.env` in each terminal as shown in the README. The app does not load it automatically. Enter the same key in the administrator panel.

## First audio request

Silero VAD downloads its pinned v5.1.2 release on first use. To populate the cache before recording:

```bash
python -c "from app.utils.vad_cleaner import prepare_vad; prepare_vad()"
```

Run `python -m app.create_db` with the same configuration and working directory as the API. It creates missing tables without migrating old schemas. Keep database and checkpoint files trusted; the legacy formats use pickle/PyTorch serialization.
