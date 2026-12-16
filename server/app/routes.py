"""Leaderboard routes: POST /scores saves a score and returns its rank, GET /scores returns the top scores. The full API contract is in server/README.md."""

from fastapi import APIRouter, HTTPException
from pydantic import BaseModel, Field, StringConstraints
from typing import Annotated

from app.db import Conn

router = APIRouter()


class ScoreIn(BaseModel):
    name: Annotated[str, StringConstraints(strip_whitespace=True, min_length = 1, max_length = 12, pattern=r"^[A-Za-z0-9 _-]+$")]
    score: int = Field(ge=1, le=10000)


@router.post("/scores", status_code=201)
def add_score(conn: Conn, score: ScoreIn):
    cursor = conn.execute("""
        WITH new AS (
            INSERT INTO scores (name, score)
            VALUES (%s, %s)
            RETURNING id, name, score
        )
        SELECT
            (SELECT COUNT(*) FROM scores s
             WHERE s.score > new.score
                OR (s.score = new.score AND s.id < new.id)) + 1 AS rank,
            new.id, new.name, new.score
        FROM new
    """, (score.name, score.score))
    return cursor.fetchone()


@router.get("/scores")
def get_scores(conn: Conn, limit: int = 10) -> list[dict]:
    if limit <= 0 or limit > 100:
        raise HTTPException(status_code=422, detail="Incorrect limit, must be between 1-100")
    cursor = conn.execute("""
        SELECT ROW_NUMBER() OVER (ORDER BY score DESC, id) AS rank,
        name, score
        FROM scores
        ORDER BY score DESC, id
        LIMIT %s
    """, (limit,))
    return cursor.fetchall()

    


