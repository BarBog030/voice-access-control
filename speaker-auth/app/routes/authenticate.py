"""Audio upload endpoints for open-set speaker identification."""
from pathlib import Path
from tempfile import TemporaryDirectory
import wave

from fastapi import APIRouter, Depends, File, HTTPException, Request, UploadFile
from sqlalchemy.orm import Session

from app.db.session import get_db
from app.services.identification import identify_speaker
from app.utils.audio import process_uploaded_file
from config import MAX_UPLOAD_BYTES, SAMPLE_RATE

router = APIRouter()


def validate_size(data: bytes):
    if not data:
        raise HTTPException(status_code=400, detail="No audio data received")
    if len(data) > MAX_UPLOAD_BYTES:
        raise HTTPException(status_code=413, detail="Audio exceeds the upload limit")


@router.post("/authenticate")
def authenticate_by_upload(file: UploadFile = File(...), db: Session = Depends(get_db)):
    extension = Path(file.filename or "").suffix.lower()
    if extension not in {".wav", ".flac"}:
        raise HTTPException(status_code=400, detail="Only WAV and FLAC files are supported")
    data = file.file.read(MAX_UPLOAD_BYTES + 1)
    validate_size(data)
    with TemporaryDirectory() as directory:
        path = Path(directory) / f"audio{extension}"
        path.write_bytes(data)
        return identify_speaker(process_uploaded_file(str(path)), db)


@router.post("/authenticate/pcm")
async def authenticate_from_pcm(
    request: Request,
    sample_rate: int = SAMPLE_RATE,
    num_channels: int = 1,
    sample_width: int = 2,
    db: Session = Depends(get_db),
):
    if sample_rate != SAMPLE_RATE or num_channels != 1 or sample_width != 2:
        raise HTTPException(status_code=400, detail="Expected 16 kHz mono 16-bit PCM")
    data = bytearray()
    async for chunk in request.stream():
        data.extend(chunk)
        if len(data) > MAX_UPLOAD_BYTES:
            raise HTTPException(status_code=413, detail="Audio exceeds the upload limit")
    validate_size(data)
    if len(data) % sample_width:
        raise HTTPException(status_code=400, detail="Incomplete PCM sample")
    # Audio processing and database access are blocking; keep them off the event loop.
    from starlette.concurrency import run_in_threadpool
    return await run_in_threadpool(_identify_pcm, bytes(data), db)


def _identify_pcm(data: bytes, db: Session):
    with TemporaryDirectory() as directory:
        path = str(Path(directory) / "audio.wav")
        with wave.open(path, "wb") as audio:
            audio.setnchannels(1)
            audio.setsampwidth(2)
            audio.setframerate(SAMPLE_RATE)
            audio.writeframes(data)
        return identify_speaker(process_uploaded_file(path), db)
