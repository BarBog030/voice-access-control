import torch
import torch.nn as nn
from config import DEVICE

class NN_BaseModel(nn.Module):
    """
    Base class for neural network models.
    """
    def _load_from(self, saved_model_path):
        """
        Load model from saved model.
        """
        var_dict = torch.load(saved_model_path, map_location=DEVICE)
        self.load_state_dict(var_dict["model_state_dict"])