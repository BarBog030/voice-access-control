import os
import random
import argparse
import librosa
import numpy as np
import soundfile as sf
from glob import glob
from audiomentations import TimeStretch

import config


# ----- AUGMENTATION FUNCTIONS -----

def load_audio(path, sr=config.SAMPLE_RATE):
    audio, orig_sr = librosa.load(path, sr=None, mono=True)
    if orig_sr != sr:
        audio = librosa.resample(audio, orig_sr=orig_sr, target_sr=sr)
    return audio


def add_musan_noise(audio, musan_dir=config.MUSAN_NOISE_PATH, snr_db=10):
    noise_files = glob(os.path.join(musan_dir, "**/*.wav"), recursive=True)
    if not noise_files:
        raise ValueError("No noise files found in MUSAN directory.")
    noise_path = random.choice(noise_files)
    noise = load_audio(noise_path)
    if noise.size == 0:
        raise ValueError(f"Noise recording is empty: {noise_path}")

    if len(noise) < len(audio):
        noise = np.tile(noise, int(np.ceil(len(audio) / len(noise))))
    noise = noise[:len(audio)]

    # Adjust noise to desired SNR
    audio_power = np.mean(audio ** 2)
    noise_power = np.mean(noise ** 2)
    if audio_power == 0 or noise_power == 0:
        return audio  # Return original audio if power is zero
    desired_noise_power = audio_power / (10 ** (snr_db / 10))
    noise = noise * np.sqrt(desired_noise_power / (noise_power + 1e-8))

    # Add noise to audio
    noisy_audio = audio + noise
    
    # Clip to [-1, 1] for normalized audio
    noisy_audio = np.clip(noisy_audio, -1.0, 1.0)

    return noisy_audio


def apply_speed_perturbation(audio, sample_rate=config.SAMPLE_RATE, speed=1.0):
    if speed == 1.0:
        return audio

    # Ensure the audio is a NumPy array of type float32
    if not isinstance(audio, np.ndarray):
        audio = np.array(audio, dtype=np.float32)
    else:
        audio = audio.astype(np.float32)

    # Ensure the audio is mono
    if audio.ndim > 1:
        audio = np.mean(audio, axis=1)

    # Initialize the TimeStretch transform with the desired rate
    transform = TimeStretch(
        min_rate=speed,
        max_rate=speed,
        leave_length_unchanged=False,
        p=1.0,
        method="signalsmith_stretch"
    )

    # Apply the transform
    augmented_audio = transform(samples=audio, sample_rate=sample_rate)

    return augmented_audio
        

def spec_aug(features):
    """
    Apply SpecAugment to the features.
    """

    time_steps, n_mfcc = features.shape
    output = features.copy()

    if np.random.random() < 0.5:
        num_freq_masks = np.random.randint(0, config.SPECAUG_FREQ_MASK_MAX_NUM + 1)
        for _ in range(num_freq_masks):
            f = np.random.randint(0, config.SPECAUG_FREQ_MASK_MAX_WIDTH)
            f0 = np.random.randint(0, max(1, n_mfcc - f))
            output[:, f0:f0 + f] = 0.0

    if np.random.random() < 0.5:
        num_time_masks = np.random.randint(0, config.SPECAUG_TIME_MASK_MAX_NUM + 1)
        for _ in range(num_time_masks):
            t = np.random.randint(0, config.SPECAUG_TIME_MASK_MAX_WIDTH)
            t0 = np.random.randint(0, max(1, time_steps - t))
            output[t0:t0 + t, :] = 0.0

    return output


def extract_mfcc(audio):
    mfcc = librosa.feature.mfcc(y=audio, sr=config.SAMPLE_RATE, n_mfcc=config.N_MFCC).T
    mfcc = (mfcc - np.mean(mfcc, axis=0)) / (np.std(mfcc, axis=0) + 1e-8)
    return mfcc


# ----- MAIN AUGMENTATION ENTRY -----

def augment_and_save(input_path, output_path, method="musan", speed=1.0, apply_spec=False):
    audio = load_audio(input_path)

    if method == "musan":
        audio = add_musan_noise(audio)
    elif method == "speed":
        audio = apply_speed_perturbation(audio, speed=speed)
    elif method == "none":
        pass
    else:
        raise ValueError(f"Unsupported method: {method}")

    if apply_spec:
        mfcc = extract_mfcc(audio)
        mfcc = spec_aug(mfcc)
        # Reconstruct waveform from augmented MFCC? Not practical.
        # So we skip saving waveform if specaug is applied
        print("SpecAug applied to MFCCs. Not saving waveform.")
        return

    if audio.ndim == 1:
        audio = np.expand_dims(audio, axis=1)  # shape: [samples, 1]

    sf.write(output_path, audio, config.SAMPLE_RATE)
    print(f"Saved augmented audio to: {output_path}")

# ----- SCRIPT ENTRY -----

if __name__ == "__main__":

    parser = argparse.ArgumentParser(description="Apply augmentation to FLAC file.")
    parser.add_argument("--input", required=True, help="Path to input FLAC file")
    parser.add_argument("--output", required=True, help="Path to output FLAC file")
    parser.add_argument("--method", choices=["musan", "speed", "none"], default="musan", help="Augmentation method")
    parser.add_argument("--speed", type=float, default=1.0, help="Speed factor (used only if method=speed)")
    parser.add_argument("--specaug", action="store_true", help="Apply SpecAugment to MFCCs (no output saved)")

    args = parser.parse_args()

    augment_and_save(
        input_path=args.input,
        output_path=args.output,
        method=args.method,
        speed=args.speed,
        apply_spec=args.specaug
    )
