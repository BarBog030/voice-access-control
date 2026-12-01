import torch
import numpy as np

def cosine_similarity(embedding1: np.ndarray, embedding2: np.ndarray) -> float:
    """
    Calculate cosine similarity between two embeddings.
    """
    cos = torch.nn.CosineSimilarity(dim=0, eps=1e-6)
    return cos(torch.from_numpy(embedding1), torch.from_numpy(embedding2)).item()