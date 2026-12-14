import os
from pathlib import Path

import pytest
from fastapi.testclient import TestClient
from psycopg import sql

from app.db import pool
from app.main import app

SCHEMA = Path(__file__).parent.parent / "db" / "schema.sql"


@pytest.fixture(scope="session")
def api():
    # These tests wipe the database, so refuse to run on the real one
    if not os.environ.get("PGDATABASE", "").endswith("_test"):
        pytest.exit("Run the tests with: docker compose run --rm test", returncode=1)

    with TestClient(app) as client:
        # Start from the current schema.sql every time
        with pool.connection() as conn:
            conn.execute("DROP SCHEMA public CASCADE")
            conn.execute("CREATE SCHEMA public")
            conn.execute(SCHEMA.read_text(encoding="utf-8"))
        yield client


@pytest.fixture
def client(api):
    """The API with an empty leaderboard."""
    with pool.connection() as conn:
        tables = conn.execute("SELECT tablename FROM pg_tables WHERE schemaname = 'public'").fetchall()
        for table in tables:
            name = sql.Identifier(table["tablename"])
            conn.execute(sql.SQL("TRUNCATE {} RESTART IDENTITY CASCADE").format(name))
    return api


@pytest.fixture
def submit(client):
    """Saves a score, checks that it worked, and returns the response."""

    def _submit(name, score):
        response = client.post("/scores", json={"name": name, "score": score})
        assert response.status_code == 201, response.text
        return response.json()

    return _submit
