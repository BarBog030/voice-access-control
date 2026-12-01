from fastapi import FastAPI
from contextlib import asynccontextmanager
from app.routes import register, authenticate, admin
from app.core import model_loader
from config import MODEL_PATH

@asynccontextmanager
async def lifespan(app: FastAPI):
    # Startup code
    model_loader.load_model(saved_model_path=MODEL_PATH)
    yield

app = FastAPI(title="Speaker-Auth API", lifespan=lifespan)

# Register routes
app.include_router(register.router)
app.include_router(authenticate.router)
app.include_router(admin.router)