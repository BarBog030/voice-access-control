import multiprocessing
from pathlib import Path
import vad_cleaner
import pickle
import os
import csv
import config
from voice_features import get_features
from concurrent.futures import ProcessPoolExecutor, as_completed


def process_utterance(speaker_id, utt_path):
    print(f"Processing: {utt_path} (Speaker: {speaker_id})")
    base_uid = f"{speaker_id}_{os.path.basename(utt_path)}"
    results = {}

    # The preserved entry point prepares clean, variable-length features only.
    feature_clean = get_features(utt_path, apply_augment=False, use_logmel=config.USE_LOGMEL)
    if feature_clean is not None and feature_clean.shape[0] >= config.SEQ_LEN:
        results[base_uid] = feature_clean

    return results if results else None


def process_and_save_features(csv_path, pickle_path):
    """
    Process utterances from a CSV file and save features to a pickle file.
    """
    feature_dict = {}

    # Load utterances from CSV file
    with open(csv_path, "r") as f:
        reader = csv.reader(f)
        utterances = [(speaker_id, utt_path) for speaker_id, utt_path in reader]
    if not utterances:
        raise ValueError(f"The manifest contains no utterances: {csv_path}")

    # Multi-processing to process utterances in parallel
    vad_cleaner.prepare_vad()
    with ProcessPoolExecutor(max_workers=max(1, config.NUMBER_OF_PROCESSES),
                             mp_context=multiprocessing.get_context("spawn")) as executor:
        future_to_uid = {executor.submit(process_utterance, speaker_id, utt_path): (speaker_id, utt_path) for speaker_id, utt_path in utterances}
        for future in as_completed(future_to_uid):
            result = future.result()
            if result is not None:
                feature_dict.update(result)

    # Save features to pickle file
    if not feature_dict:
        raise ValueError("No recordings produced features long enough for the configured sequence")
    Path(pickle_path).parent.mkdir(parents=True, exist_ok=True)
    with open(pickle_path, "wb") as out:
        pickle.dump(feature_dict, out, protocol=pickle.HIGHEST_PROTOCOL)
    print(f"Saved features to {pickle_path}")

if __name__ == '__main__':
    # Process and save training data
    # print("Processing training data...")
    # process_and_save_features(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH, config.TRAIN_FEATURES_PICKLE_PATH_LIBRISPEECH)

    # Process and save eval data
    # print("Processing eval data...")
    # process_and_save_features(config.EVAL_COMBINED_DATA_CSV_PATH_LIBRISPEECH, config.EVAL_FEATURES_PICKLE_PATH_LIBRISPEECH)

    # Process and save testing data
    print("Processing testing data...")
    process_and_save_features(config.TEST_COMBINED_DATA_CSV_PATH_LIBRISPEECH, config.TEST_FEATURES_PICKLE_PATH_LIBRISPEECH)
