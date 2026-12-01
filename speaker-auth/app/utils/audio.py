import numpy as np
from app.ml.inference import run_inference
from app.utils.voice_features import get_features
from app.core import model_loader
from fastapi import HTTPException

def process_uploaded_file(file_path):
    if model_loader.model is None:
        raise HTTPException(status_code=500, detail="Model is not loaded. Please try again later.")

    features = get_features(file_path)
    if features is None:
        return None
    
    emb = run_inference(features, model_loader.model)
    return emb


def process_uploaded_files(file_paths):
    embeddings = []

    if model_loader.model is None:
        raise HTTPException(status_code=500, detail="Model is not loaded. Please try again later.")
    
    for path in file_paths:
        features = get_features(path)
        if features is None:
            return None
          
        emb = run_inference(features, model_loader.model)
        if emb is None:
            return None
        embeddings.append(emb)

    return np.mean(embeddings, axis=0)
