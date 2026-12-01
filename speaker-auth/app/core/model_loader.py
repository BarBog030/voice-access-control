from pathlib import Path

from app.ml.model_lstm import get_lstm_model

model = None

def load_model(saved_model_path: str):
    global model
    if not Path(saved_model_path).is_file():
        raise FileNotFoundError("Provide a trusted checkpoint using MODEL_PATH; see pretrained-models/README.md")
    model = get_lstm_model(saved_model_path=saved_model_path)
