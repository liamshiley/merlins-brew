# Leaderboard server

FastAPI and PostgreSQL, both running in Docker.

## Commands
Run these from the project folder.

| | |
|---|---|
| First time only | `cp .env.example .env`, then change the password in `.env` |
| Start | `docker compose up -d --build` |
| Run the tests | `docker compose run --rm test` |
| Run some of the tests | `docker compose run --rm test pytest -k limit` |
| See API errors | `docker compose logs -f api` |
| Open the database | `docker compose exec db psql -U merlin merlins_brew` |
| Stop | `docker compose down` |
| Apply a changed `schema.sql` (**deletes all scores**) | `docker compose down -v`, then start again |

Try the API in a browser at http://127.0.0.1:8000/docs

After changing `requirements.txt`, add `--build` to the test command too.

## API
The game and the tests both rely on this.

### `POST /scores`
Saves a score.

    {"name": "Liam", "score": 13}

Returns `201` with the saved score and its place on the leaderboard:

    {"id": 1, "name": "Liam", "score": 13, "rank": 4}

Returns `422`, and saves nothing, if the input is invalid:
- `name`: 1 to 12 characters after removing spaces from both ends. Only A-Z, a-z, 0-9, space, `_` and `-`.
- `score`: a whole number from 1 to 10000

### `GET /scores?limit=10`
Returns `200` with the top scores, or `[]` if there are none:

    [{"rank": 1, "name": "Liam", "score": 13}]

- Highest score first. For a tie, the earlier one ranks higher, so every row has its own rank.
- `limit`: 1 to 100, 10 if not given. Anything else returns `422`.
- The same name can appear more than once.

### `GET /health`
Returns `200` if the API is running and can reach the database.
