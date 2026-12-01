import os

import multiprocessing
import torch

# Optional dataset location; no machine-specific paths are required.
BASE_DATA_PATH = os.getenv("SPEAKER_DATA_DIR", os.path.join(os.path.dirname(__file__), "data"))

# Audio settings
SAMPLE_RATE = 16000
N_MFCC = 40
N_LOGMEL = 40
USE_LOGMEL = True
USE_MFCC_DELTAS = False
MODEL_ARCHITECTURE = os.getenv("MODEL_ARCHITECTURE", "lstm")
RESUME_MODEL_PATH = os.getenv("RESUME_MODEL_PATH")
INPUT_FEATURES = N_LOGMEL if USE_LOGMEL else N_MFCC * (3 if USE_MFCC_DELTAS else 1)

# LSTM Neural network settings
LSTM_HIDDEN_SIZE = 128
LSTM_NUM_LAYERS = 2
BIDIRECTIONAL = True
USE_ATTENTION = True
USE_STAT_POOLING = True
BATCH_OUTPUT_AGGREGATION_MEAN = True
LEARNING_RATE = 0.000141
SEQ_LEN = 350
SEQ_LEN_SLIDING_WINDOW = 350 # Length of sequence for LSTM sliding window

SAVE_MODEL_FREQUENCY = 1000

TRIPLET_LOSS_MARGIN = 0.3

# Legacy triplet batch setting; online training uses the speaker/utterance counts below.
BATCH_SIZE = 8

# Retained experiment configuration; the thesis comparison reports 50,000 steps.
NUM_OF_STEPS = 17001

# Number of processes to use for data processing
NUMBER_OF_PROCESSES = max(1, int(os.environ.get("SLURM_CPUS_PER_TASK", multiprocessing.cpu_count())))

# Evaluation settings
USE_SLIDING_WINDOW_INFERENCE = True
SLIDING_WINDOW_STEP = int(SEQ_LEN * 0.4) # 60% overlap
NUM_EVAL_TRIPLETS = 10000 # Number of triplets to evaluate for computing Equal Error Rate (EER).
                          # Both the number of positive trials and number of negative trials will be equal to this number.
EVAL_THRESHOLD_STEP = 0.001

# Device to use for training
DEVICE = torch.device('cuda:0' if torch.cuda.is_available() else 'cpu')

# Online hard triplets mining
N_SPEAKERS_PER_BATCH = 10
N_UTTERANCES_PER_SPEAKER = 8


# Directory to save MFCCs in pickle format
TRAIN_FEATURES_PICKLE_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'features_cache', 'train_logmel_vad_aug_trimmed_350.pkl')
EVAL_FEATURES_PICKLE_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'features_cache', 'eval_logmel_vad_combined.pkl')
TEST_FEATURES_PICKLE_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'features_cache', 'test_logmel_vad_combined.pkl')

TRAIN_DATA_CSV_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'csv', 'LibriSpeech-train-CSV.csv')
EVAL_DATA_CSV_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'csv', 'LibriSpeech-eval-CSV.csv')
EVAL_COMBINED_DATA_CSV_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'csv', 'LibriSpeech-eval-combined-CSV.csv')
TEST_DATA_CSV_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'csv', 'LibriSpeech-test-CSV.csv')
TEST_COMBINED_DATA_CSV_PATH_LIBRISPEECH = os.path.join(BASE_DATA_PATH, 'data-librispeech', 'csv', 'LibriSpeech-test-combined-CSV.csv')

# Data augmentation settings
# Helpers use these settings; the preserved preprocessing entry point is clean-only.
MUSAN_NOISE_PATH = os.path.join(BASE_DATA_PATH, 'data-musan', 'noise')
SPECAUG_FREQ_MASK_MAX_NUM = 2
SPECAUG_FREQ_MASK_MAX_WIDTH = 5
SPECAUG_TIME_MASK_MAX_NUM = 2
SPECAUG_TIME_MASK_MAX_WIDTH = 12

# Logs directory
LOGS_PATH = os.path.join(os.path.dirname(__file__), 'Logs')


# Path to save the trained model
MODEL_PATH = os.path.join(LOGS_PATH, 'Models', 'model.pt')
