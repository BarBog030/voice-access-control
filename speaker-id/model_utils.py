import torch
import torch.nn as nn
import time
import os

import config

class NN_BaseModel(nn.Module):
    """
    Base class for neural network models.
    """
    def _load_from(self, saved_model_path):
        """
        Load model from saved model.
        """
        var_dict = torch.load(saved_model_path, map_location=config.DEVICE)
        self.load_state_dict(var_dict["model_state_dict"])


def NN_save_model(saved_model_path, model, loss_func_outcomes, start_time):
    """
    Save the neural network model on disk
    """
    training_time = time.time() - start_time
    os.makedirs(os.path.dirname(saved_model_path) or ".", exist_ok=True)
    if not saved_model_path.endswith('.pt'):
        saved_model_path += '.pt'
    
    torch.save({
        "model_state_dict": model.state_dict(),
        "loss_func_outcomes": loss_func_outcomes,
        "training_time": training_time
    }, saved_model_path)
