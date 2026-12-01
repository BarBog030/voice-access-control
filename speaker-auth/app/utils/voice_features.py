import librosa
import numpy as np
from config import SAMPLE_RATE, USE_LOGMEL, N_LOGMEL, N_MFCC, MIN_AUDIO_DURATION_SECONDS, SEQ_LEN_SLIDING_WINDOW, SLIDING_WINDOW_STEP
from app.utils.vad_cleaner import apply_silero_vad
from fastapi import HTTPException

def get_features(audio_path):
    try:
        audio, sr = librosa.load(audio_path, sr=None)
    except Exception as exc:
        raise HTTPException(status_code=400, detail="Unable to decode audio") from exc

    if len(audio.shape) == 2:
        audio = librosa.to_mono(audio.T)

    # Resample audio to 16kHz if necessary
    if sr != SAMPLE_RATE:
        audio = librosa.resample(y=audio, orig_sr=sr, target_sr=SAMPLE_RATE)
        sr = SAMPLE_RATE

    # Apply Silero VAD (Voice activity detection)
    audio = apply_silero_vad(audio, sample_rate=sr)

    if len(audio) < sr * MIN_AUDIO_DURATION_SECONDS:
        raise HTTPException(status_code=400, detail=f"Audio is too short. Minimum duration is {MIN_AUDIO_DURATION_SECONDS} seconds.")

    # Extract Features
    if USE_LOGMEL:
        # Compute log-mel spectrogram
        features = librosa.feature.melspectrogram(
            y=audio,
            sr=sr,
            n_mels=N_LOGMEL,
            n_fft=400,
            hop_length=160,
            fmin=20,
            fmax=sr // 2
        )
        features = librosa.power_to_db(features, ref=np.max)
    else:
        # Compute MFCCs
        mfccs = librosa.feature.mfcc(
            y=audio,
            sr=sr,
            n_mfcc=N_MFCC,
            n_fft=400,
            hop_length=160
        )
        features = mfccs
    
    features = features.T # (time, n_features)

    # Apply mean-variance normalization per utterance
    features = (features - np.mean(features, axis=0)) / (np.std(features, axis=0) + 1e-8)

    return features


def get_sliding_window_features(features_sequence):
    """
    Get sliding window features sequence.
    """
    sliding_windows = []
    start = 0
    while start + SEQ_LEN_SLIDING_WINDOW <= features_sequence.shape[0]:
        sliding_windows.append(features_sequence[start: start + SEQ_LEN_SLIDING_WINDOW, :])
        start += SLIDING_WINDOW_STEP
    return sliding_windows
