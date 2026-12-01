from pydantic import BaseModel
from typing import List

class UserCreate(BaseModel):
    username: str

class EmbeddingCreate(BaseModel):
    user_id: int
    vector: List[float]