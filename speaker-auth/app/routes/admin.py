"""Administrative operations require a server-configured API key."""
import secrets
from fastapi import APIRouter, Depends, Header, HTTPException
from sqlalchemy.orm import Session
from app.db.session import get_db
from app.db.models import User, Embedding
from config import ADMIN_API_KEY


def require_admin(x_admin_key: str = Header(default="")):
    if not ADMIN_API_KEY:
        raise HTTPException(status_code=503, detail="Administration is not configured")
    if not secrets.compare_digest(x_admin_key.encode("utf-8"), ADMIN_API_KEY.encode("utf-8")):
        raise HTTPException(status_code=401, detail="Invalid administrator key")


router = APIRouter(prefix="/admin", dependencies=[Depends(require_admin)])


@router.get("/users")
def get_users(db: Session = Depends(get_db)):
    return [{"id": user.id, "username": user.username, "created_at": user.created_at.isoformat()}
            for user in db.query(User).all()]


@router.delete("/users/{user_id}")
def delete_user(user_id: int, db: Session = Depends(get_db)):
    user = db.query(User).filter(User.id == user_id).first()
    if user is None:
        raise HTTPException(status_code=404, detail="User not found")
    db.query(Embedding).filter(Embedding.user_id == user_id).delete()
    db.delete(user)
    db.commit()
    return {"message": "User deleted successfully"}
