import numpy as np
import torch
from app.utils.voice_features import get_sliding_window_features
from config import DEVICE



# Sliding window inference
def run_inference(features, model):
    model.eval()
    with torch.no_grad():
        sliding_windows = get_sliding_window_features(features)
        if not sliding_windows:
            return None
        batch_input = torch.from_numpy(np.stack(sliding_windows)).float().to(DEVICE)
        batch_output = model(batch_input)
        aggregated_output = torch.mean(batch_output, dim=0)

        return aggregated_output.cpu().numpy()
