"""Pinned, lazily loaded Silero VAD with serialized recurrent-state access."""
from functools import lru_cache
from threading import Lock
import numpy as np
import torch
from config import SAMPLE_RATE

_vad_lock = Lock()


@lru_cache(maxsize=1)
def _load_vad():
    return torch.hub.load(
        repo_or_dir="snakers4/silero-vad:v5.1.2",
        model="silero_vad",
        force_reload=False,
        trust_repo=True,
    )


def prepare_vad():
    """Populate the Hub cache before spawning preprocessing workers."""
    with _vad_lock:
        _load_vad()


def apply_silero_vad(audio, sample_rate=SAMPLE_RATE, threshold=0.5,
                     min_speech_duration_ms=250, min_silence_duration_ms=100):
    audio_tensor = torch.from_numpy(np.asarray(audio, dtype=np.float32))
    with _vad_lock:
        model, utils = _load_vad()
        speech_timestamps = utils[0](
            audio_tensor, model, sampling_rate=sample_rate, threshold=threshold,
            min_speech_duration_ms=min_speech_duration_ms,
            min_silence_duration_ms=min_silence_duration_ms,
        )
    if not speech_timestamps:
        return np.array([], dtype=np.float32)
    return torch.cat([audio_tensor[segment["start"]:segment["end"]]
                      for segment in speech_timestamps]).numpy()
