"""Enroll a speaker using three recordings in one database transaction."""
from pathlib import Path
from tempfile import TemporaryDirectory
import pickle

from fastapi import APIRouter, Depends, File, Form, HTTPException, UploadFile
from sqlalchemy.exc import IntegrityError
from sqlalchemy.orm import Session
from app.db.models import User, Embedding
from app.db.session import get_db
from app.routes.authenticate import validate_size
from app.utils.audio import process_uploaded_files
from config import MAX_UPLOAD_BYTES

router = APIRouter()


@router.post("/register")
def register_user(name: str = Form(...), file1: UploadFile = File(...),
                  file2: UploadFile = File(...), file3: UploadFile = File(...),
                  db: Session = Depends(get_db)):
    name = name.strip()
    if not name or len(name) > 100:
        raise HTTPException(status_code=400, detail="Name must contain 1 to 100 characters")
    with TemporaryDirectory() as directory:
        paths = []
        for index, file in enumerate((file1, file2, file3)):
            extension = Path(file.filename or "").suffix.lower()
            if extension not in {".wav", ".flac"}:
                raise HTTPException(status_code=400, detail="Only WAV and FLAC files are supported")
            data = file.file.read(MAX_UPLOAD_BYTES + 1)
            validate_size(data)
            path = Path(directory) / f"{index}{extension}"
            path.write_bytes(data)
            paths.append(str(path))
        vector = process_uploaded_files(paths)
        if vector is None:
            raise HTTPException(status_code=400, detail="Audio processing failed")
        try:
            user = User(username=name)
            db.add(user)
            db.flush()
            db.add(Embedding(user_id=user.id, vector=pickle.dumps(vector.tolist())))
            db.commit()
        except IntegrityError:
            db.rollback()
            raise HTTPException(status_code=409, detail="Username is already registered")
    return {"message": f"User '{name}' registered successfully."}
