"""Select an architecture explicitly instead of editing training scripts."""
import config


def get_model(saved_model_path=None):
    if config.MODEL_ARCHITECTURE == "lstm":
        from lstm import get_lstm_model
        return get_lstm_model(saved_model_path)
    if config.MODEL_ARCHITECTURE == "ecapa_tdnn":
        from ecapa_tdnn import get_ecapa_tdnn_model
        return get_ecapa_tdnn_model(saved_model_path)
    raise ValueError("MODEL_ARCHITECTURE must be lstm or ecapa_tdnn")
