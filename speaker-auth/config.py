import os
import torch

# Database
DATABASE_URL = os.getenv("DATABASE_URL", "sqlite:///./speaker.db")

# Model
BASE_DIR = os.path.dirname(__file__) 
MODEL_ARCHITECTURE = os.getenv("MODEL_ARCHITECTURE", "lstm")
MODEL_PATH = os.getenv("MODEL_PATH", os.path.join(BASE_DIR, "pretrained-models", "logmel-80000-lstm-stat-pool.pt"))
THRESHOLD_COSINE_AUTH = float(os.getenv("AUTH_THRESHOLD", "0.54"))
ADMIN_API_KEY = os.getenv("ADMIN_API_KEY", "")
MAX_UPLOAD_BYTES = 10 * 1024 * 1024

# Device
DEVICE = torch.device('cuda:0' if torch.cuda.is_available() else 'cpu')

# Audio settings
SAMPLE_RATE = 16000
USE_LOGMEL = True
N_LOGMEL = 40
N_MFCC = 40
INPUT_FEATURES = N_LOGMEL if USE_LOGMEL else N_MFCC
MIN_AUDIO_DURATION_SECONDS = 3.0

# LSTM Neural network settings
LSTM_HIDDEN_SIZE = 128
LSTM_NUM_LAYERS = 2
BIDIRECTIONAL = True
USE_ATTENTION = True
USE_STAT_POOLING = True
BATCH_OUTPUT_AGGREGATION_MEAN = True 

# Sliding window settings
SEQ_LEN_SLIDING_WINDOW = 300
SLIDING_WINDOW_STEP = int(SEQ_LEN_SLIDING_WINDOW * 0.4) # 60% overlap

# Embedding
EMBEDDING_DIM = 256

# Upload settings
UPLOAD_FOLDER = "uploads/"
