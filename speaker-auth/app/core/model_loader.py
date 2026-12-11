from pathlib import Path

from config import MODEL_ARCHITECTURE

model = None

def load_model(saved_model_path: str):
    global model
    if MODEL_ARCHITECTURE == "lstm":
        from app.ml.model_lstm import get_lstm_model
        factory = get_lstm_model
    elif MODEL_ARCHITECTURE == "ecapa_tdnn":
        from app.ml.model_ecapa_tdnn import get_ecapa_tdnn_model
        factory = get_ecapa_tdnn_model
    else:
        raise ValueError("MODEL_ARCHITECTURE must be lstm or ecapa_tdnn")
    if not Path(saved_model_path).is_file():
        raise FileNotFoundError("Provide a trusted checkpoint using MODEL_PATH; see pretrained-models/README.md")
    model = factory(saved_model_path=saved_model_path)
