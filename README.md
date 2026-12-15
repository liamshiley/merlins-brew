# Merlin's Brew

A 2D arcade game in C and SDL2: catch falling ingredients in recipe order, then post your score to an online leaderboard.

![Gameplay](gameplay.gif)
*10 seconds of gameplay: the cauldron catching ingredients while the recipe list on the left updates.*

## Features

- Arcade gameplay in C with SDL2, SDL2_image and SDL2_ttf: 3 hearts, a 5-ingredient recipe, and spawning that speeds up every 3 recipes.
- Four screens (Title, Gameplay, Game over, Leaderboard) run by a table-driven state machine.
- Online leaderboard: enter a name, submit your score, see your rank and the top 10.
- Non-blocking network client: requests run on a background thread, so the game never freezes waiting for the server.
- The game still plays when the server is down: the leaderboard just shows "Leaderboard offline".
- REST API in FastAPI and PostgreSQL, run with Docker Compose, with 42 pytest tests that run in their own container.

## How to play

| Input | Action |
|---|---|
| Left / Right arrows | Move the cauldron |
| Mouse | Click menu buttons |
| Typing, Backspace, Enter | Enter your name on the Game over screen and submit it |
| Esc | Leave the leaderboard |

Ingredients fall from the top of the screen. The recipe on the left shows what to catch, in order, and the next one has a yellow frame. Catching the wrong ingredient costs one of your 3 hearts; missing one costs nothing. Finishing a recipe adds 1 to your score and gives you a new recipe. The game ends when you run out of hearts.

Names can be 1 to 12 characters: letters, digits, spaces, `_` and `-`. A score of 0 can't be submitted.

## Build and run the game

### Windows (MSYS2)

The Makefile expects [MSYS2](https://www.msys2.org/) installed at `C:\msys64`. In an MSYS2 terminal, install the mingw64 toolchain and libraries:

```
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-make mingw-w64-x86_64-SDL2 mingw-w64-x86_64-sdl2-image mingw-w64-x86_64-sdl2-ttf mingw-w64-x86_64-curl mingw-w64-x86_64-cjson
```

Then, from the repo root in PowerShell:

```
mingw32-make
powershell -ExecutionPolicy Bypass -File copy-dlls.ps1
.\MerlinsBrew.exe
```

`copy-dlls.ps1` copies every DLL the game needs from MSYS2 next to the exe, so it also runs with a double-click. Run it again after updating the libraries.

### Linux

Install the compiler and the development packages for SDL2, SDL2_image, SDL2_ttf, libcurl and cJSON. On Ubuntu or Debian:

```
sudo apt install build-essential libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev libcurl4-openssl-dev libcjson-dev
```

Then, from the repo root:

```
make
./MerlinsBrew
```

## Run the leaderboard server

The server is a FastAPI app and a PostgreSQL database, both in Docker. From the repo root:

```
cp .env.example .env
docker compose up -d --build
```

Set a password in `.env` before starting. The API is then at `http://127.0.0.1:8000`, with interactive docs at `/docs`. To run the tests:

```
docker compose run --rm test
```

The game reads the server address from `server.txt` next to the exe, and defaults to `http://127.0.0.1:8000`. There is no public server, so run it locally.

For the API contract (`POST /scores`, `GET /scores?limit=N`, `GET /health`) and every other command, see [server/README.md](server/README.md).

![Submitting a score](leaderboard.gif)
*Typing a name on the Game over screen, submitting, seeing "You placed Nth!", then opening the leaderboard.*

## Architecture

**State machine.** Each screen is a row in a table of function pointers: `enter`, `handleEvent`, `update`, `render` and `exit`. The main loop only calls whatever the current row holds. `changeState` records a request, and the switch happens at the end of the frame, so a state never changes partway through its own update. A new screen means one enum value, its functions and one table row.

**Threaded network client.** `leaderboard.c` runs each request as a blocking libcurl call on a detached SDL thread, reads the reply with cJSON, and posts the result to the main loop as a custom SDL event. Every request has an ID, so replies that arrive after the player has moved on are ignored. Requests time out after 5 seconds, and quitting cancels any still running.

**Server.** FastAPI validates input with Pydantic and talks to PostgreSQL through a psycopg connection pool. Saving a score and working out its rank happen in one SQL statement. Only the API port is exposed, on 127.0.0.1. The tests use their own in-memory database, so they never touch real scores.

```mermaid
flowchart LR
    A[Game main loop<br/>main.c] -->|starts request| W[Worker thread<br/>leaderboard.c]
    W -->|custom event| Q[SDL event queue]
    Q -->|read each frame| A
    W -->|HTTP + JSON| F[FastAPI]
    F -->|SQL| P[(PostgreSQL)]
```

![API docs](api.gif)
*The API docs at http://127.0.0.1:8000/docs: posting a score and getting back its rank.*

## Project structure

```
main.c                 Game: gameplay, UI, the four states, main loop
leaderboard.c / .h     Threaded HTTP client for the leaderboard API
server.txt             Leaderboard server address
Makefile               Game build (Windows via MSYS2, or Linux)
copy-dlls.ps1          Copies the needed DLLs next to the exe on Windows
*.png, ENDOR___.ttf    Sprites and font
spritesheet.aseprite   Sprite source file
docker-compose.yml     API, database, and the test containers
.env.example           Template for the database password
server/
  app/main.py          Creates the API and the /health route
  app/routes.py        POST /scores and GET /scores
  app/db.py            PostgreSQL connection pool
  db/schema.sql        The scores table
  tests/               pytest tests for the API
  Dockerfile           Image for the API and the tests
  README.md            API contract and server commands
```

## Credits

- Font: Endor (`ENDOR___.ttf`) by Graham Meade & Apostrophe. Its license allows redistribution.
- Sprites: my own.
