from pathlib import Path
import csv
import os
import config

# === Paths ===
TRAINING_DATA_PATH_LIBRISPEECH = os.path.join(config.BASE_DATA_PATH, 'data-librispeech', 'train-clean-360', 'LibriSpeech', 'train-clean-360')
EVAL_DATA_PATH_LIBRISPEECH = os.path.join(config.BASE_DATA_PATH, 'data-librispeech', 'dev-clean', 'LibriSpeech', 'dev-clean')
EVAL_COMBINED_DATA_PATH_LIBRISPEECH = os.path.join(config.BASE_DATA_PATH, 'data-librispeech', 'dev-combined', 'LibriSpeech', 'dev-combined')
TEST_DATA_PATH_LIBRISPEECH = os.path.join(config.BASE_DATA_PATH, 'data-librispeech', 'test-clean', 'LibriSpeech', 'test-clean')
TEST_COMBINED_DATA_PATH_LIBRISPEECH = os.path.join(config.BASE_DATA_PATH, 'data-librispeech', 'test-combined', 'LibriSpeech', 'test-combined')


AUDIO_FORMAT = '.flac'
SPEAKER_LABEL_ID = -3    # Speaker ID is the third last element in the path

# === Function to create a CSV file ===
def create_csv_file(source_path, output_csv_path, label_index):
    if not Path(source_path).is_dir():
        raise FileNotFoundError(f"Audio source directory does not exist: {source_path}")
    print(f"Scanning: {source_path}")
    audio_filepaths = [
        os.path.join(dirpath, file)
        for dirpath, _, files in os.walk(source_path)
        for file in files if file.endswith(AUDIO_FORMAT)
    ]

    if not audio_filepaths:
        raise ValueError(f"No FLAC files found in {source_path}")
    Path(output_csv_path).parent.mkdir(parents=True, exist_ok=True)
    with open(output_csv_path, "w", newline="") as handle:
        writer = csv.writer(handle)
        for path in sorted(audio_filepaths):
            writer.writerow((Path(path).parts[label_index], path))

    print(f"CSV created: {output_csv_path} ({len(audio_filepaths)} entries)")


# === Main ===
def create_csv():
    # create_csv_file(TRAINING_DATA_PATH_LIBRISPEECH, config.TRAIN_DATA_CSV_PATH_LIBRISPEECH, SPEAKER_LABEL_ID)
    # create_csv_file(EVAL_DATA_PATH_LIBRISPEECH, config.EVAL_DATA_CSV_PATH_LIBRISPEECH, SPEAKER_LABEL_ID)
    # create_csv_file(EVAL_COMBINED_DATA_PATH_LIBRISPEECH, config.EVAL_COMBINED_DATA_CSV_PATH_LIBRISPEECH, SPEAKER_LABEL_ID)
    # create_csv_file(TEST_DATA_PATH_LIBRISPEECH, config.TEST_DATA_CSV_PATH_LIBRISPEECH, SPEAKER_LABEL_ID)
    create_csv_file(TEST_COMBINED_DATA_PATH_LIBRISPEECH, config.TEST_COMBINED_DATA_CSV_PATH_LIBRISPEECH, SPEAKER_LABEL_ID)


if __name__ == '__main__':
    create_csv()
