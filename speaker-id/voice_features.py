import os

import librosa
import random
import numpy as np
import pickle

import config
import data_processing
import data_aug
import vad_cleaner


def get_features(audio_path, apply_augment, use_logmel=False):
    """
    Extract features from audio file.
    shape: (time, n_features)
    """
    audio, sample_rate = librosa.load(audio_path, sr=None)
    
    # If audio is stereo, convert to mono
    if len(audio.shape) == 2:
        audio = librosa.to_mono(audio.T)

    # Resample audio to 16kHz if necessary
    if sample_rate != config.SAMPLE_RATE:
        audio = librosa.resample(y=audio, orig_sr=sample_rate, target_sr=config.SAMPLE_RATE)
        sample_rate = config.SAMPLE_RATE

    if apply_augment:
        # Apply speed perturbation with probability 50%
        if random.random() < 0.5:
            audio = data_aug.apply_speed_perturbation(audio, sample_rate, speed=random.uniform(0.9, 1.1))
        
        # Add MUSAN noise with probability 50%
        if random.random() < 0.5:
            audio = data_aug.add_musan_noise(audio)

    # Apply Silero VAD (Voice activity detection)
    audio = vad_cleaner.apply_silero_vad(audio, sample_rate=sample_rate)

    # Edge case: too short after VAD
    if len(audio) < 160:  # ~10ms of audio at 16kHz
        return None

    # Extract Features
    if use_logmel:
        # Compute log-mel spectrogram
        features = librosa.feature.melspectrogram(
            y=audio,
            sr=sample_rate,
            n_mels=config.N_LOGMEL,
            n_fft=400,
            hop_length=160,
            fmin=20,
            fmax=sample_rate // 2
        )
        features = librosa.power_to_db(features, ref=np.max)
    else:
        # Compute MFCCs
        mfccs = librosa.feature.mfcc(
            y=audio,
            sr=sample_rate,
            n_mfcc=config.N_MFCC,
            n_fft=400,
            hop_length=160
        )

        if config.USE_MFCC_DELTAS:
            if mfccs.shape[1] < 9:
                return None  # The default delta window needs at least nine frames.
            delta = librosa.feature.delta(mfccs, order=1)
            delta2 = librosa.feature.delta(mfccs, order=2)
            mfccs = np.concatenate((mfccs, delta, delta2), axis=0)

        features = mfccs

    features = features.T # (time, n_features)

    # Apply mean-variance normalization per utterance
    features = (features - np.mean(features, axis=0)) / (np.std(features, axis=0) + 1e-8)

    # Apply SpecAugment
    if apply_augment and random.random() < 0.5:
        features = data_aug.spec_aug(features)

    return features

def get_features_from_pickle(pickle_path):
    """
    Load features from pickle file.
    """
    if not os.path.isfile(pickle_path):
        raise FileNotFoundError(f"File not found: {pickle_path}")
    with open(pickle_path, 'rb') as f:
        features = pickle.load(f)
    return features


def get_anchor_positive_negative_features_from_pickle(pickled_features_dict):
    """
    Get anchor-positive-negative features triplet from pickle file.
    Anchor and positive are utterances from the same speaker.
    Negative is an utterance from a different speaker.
    """
    speaker_to_utts = {}
    for uid, features in pickled_features_dict.items():
        speaker_id = uid.split("_")[0]
        speaker_to_utts.setdefault(speaker_id, []).append((features))

    return data_processing.get_anchor_positive_negative_triplets(speaker_to_utts)


def trim_features_sequence(features_sequence):
    """
    Trim features sequence to the same length known as SEQ_LEN.
    """
    full_length = features_sequence.shape[0]
    start = random.randint(0, full_length - config.SEQ_LEN)
    trimmed_features = features_sequence[start: start + config.SEQ_LEN, :]

    return trimmed_features


def get_sliding_window_features(features_sequence):
    """
    Get sliding window features sequence.
    """
    sliding_windows = []
    start = 0
    while start + config.SEQ_LEN_SLIDING_WINDOW <= features_sequence.shape[0]:
        sliding_windows.append(features_sequence[start: start + config.SEQ_LEN_SLIDING_WINDOW, :])
        start += config.SLIDING_WINDOW_STEP
    return sliding_windows
