"""Database connection. Use it in a route by adding a `conn: Conn` parameter."""

from typing import Annotated
from fastapi import Depends
from psycopg import Connection
from psycopg.rows import dict_row
from psycopg_pool import ConnectionPool

# Opening a connection is slow, so the pool keeps some open and lends them out.
# The address and password come from the PGHOST, PGUSER, PGPASSWORD and PGDATABASE
# environment variables, which are set in docker-compose.yml.
# dict_row makes each row a dict: row["name"] instead of row[0].
pool = ConnectionPool(kwargs={"row_factory": dict_row, "connect_timeout": 5}, open=False)


def get_conn():
    # Commits when the route finishes, or rolls back if it raises an error
    with pool.connection() as conn:
        yield conn


# scope="function" commits BEFORE the response is sent. Otherwise the game could be
# told its score was saved, then load a leaderboard that doesn't have it yet.
Conn = Annotated[Connection, Depends(get_conn, scope="function")]
