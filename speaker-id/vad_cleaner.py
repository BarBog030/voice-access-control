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


def extract_voiced_audio(input_path, output_path=None):
    """Extract speech and optionally save it as FLAC."""
    from pathlib import Path
    import soundfile as sf

    with _vad_lock:
        _, utils = _load_vad()
    audio = utils[2](input_path, sampling_rate=SAMPLE_RATE).numpy()
    voiced = apply_silero_vad(audio, sample_rate=SAMPLE_RATE)
    if voiced.size == 0:
        return None
    if output_path is None:
        output_path = Path(__file__).parent / "Logs" / "vad_output" / f"{Path(input_path).stem}_voiced.flac"
    output_path = Path(output_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(output_path), voiced, SAMPLE_RATE, format="FLAC")
    return str(output_path)


if __name__ == "__main__":
    import argparse
    parser = argparse.ArgumentParser(description="Extract speech using pinned Silero VAD.")
    parser.add_argument("input", help="Input audio path")
    parser.add_argument("--output", help="Output FLAC path")
    args = parser.parse_args()
    extract_voiced_audio(args.input, args.output)
