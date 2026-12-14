from contextlib import asynccontextmanager

from fastapi import FastAPI

from app.db import Conn, pool
from app.routes import router


@asynccontextmanager
async def lifespan(app: FastAPI):
    # Runs once when the server starts, then again after the yield when it stops
    pool.open(wait=True, timeout=30)
    yield
    pool.close()


app = FastAPI(title="Merlin's Brew Leaderboard", lifespan=lifespan)
app.include_router(router)


@app.get("/health")
def health(conn: Conn):
    """Shows that the API is running and can reach the database."""
    conn.execute("SELECT 1")
    return {"status": "ok"}
