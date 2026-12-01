"""Match a query embedding to enrolled users by database identity."""
import pickle
import numpy as np
from fastapi import HTTPException
from sqlalchemy.orm import Session
from app.db.models import User, Embedding
from app.utils.cosine_sim import cosine_similarity
from config import THRESHOLD_COSINE_AUTH


def identify_speaker(vector, db: Session):
    if vector is None:
        raise HTTPException(status_code=400, detail="Audio processing failed")
    records = db.query(User, Embedding).join(Embedding, Embedding.user_id == User.id).all()
    similarities = []
    for user, embedding in records:
        # Legacy thesis checkpoints/database files must only come from trusted sources.
        reference = np.asarray(pickle.loads(embedding.vector))
        similarities.append({"user_id": user.id, "username": user.username,
                             "similarity": float(cosine_similarity(vector, reference))})
    best = max(similarities, key=lambda item: item["similarity"], default=None)
    accepted = best is not None and best["similarity"] >= THRESHOLD_COSINE_AUTH
    return {"authenticated": accepted, "matched_user": best["username"] if accepted else None,
            "similarities": similarities}
