-- The leaderboard's table(s). See server/README.md for what needs storing.
--
-- After changing this file, recreate the database (this DELETES saved scores):
--   docker compose down -v
--   docker compose up -d


CREATE TABLE scores (
    id INT PRIMARY KEY GENERATED ALWAYS AS IDENTITY,
    name varchar(12) NOT NULL,
    score int NOT NULL,
    created_at TIMESTAMPTZ DEFAULT now()
);