import pytest


def test_health(client):
    response = client.get("/health")
    assert response.status_code == 200
    assert response.json() == {"status": "ok"}


# ---------- POST /scores ----------


def test_submit_returns_the_saved_score(submit):
    saved = submit("Liam", 13)
    assert isinstance(saved.pop("id"), int)
    assert saved == {"name": "Liam", "score": 13, "rank": 1}


def test_each_score_gets_its_own_id(submit):
    assert submit("Liam", 13)["id"] != submit("Liam", 13)["id"]


def test_submit_returns_the_rank(submit):
    assert submit("Mid", 50)["rank"] == 1
    assert submit("Low", 10)["rank"] == 2
    assert submit("Top", 90)["rank"] == 1
    assert submit("Third", 20)["rank"] == 3


def test_a_tie_ranks_below_the_earlier_score(submit):
    assert submit("First", 50)["rank"] == 1
    assert submit("Second", 50)["rank"] == 2
    assert submit("Third", 50)["rank"] == 3


def test_spaces_around_the_name_are_removed(client, submit):
    assert submit("  Liam  ", 5)["name"] == "Liam"
    assert client.get("/scores").json()[0]["name"] == "Liam"


@pytest.mark.parametrize("name", ["A", "ABCDEFGHIJKL", "  ABCDEFGHIJKL  ", "Merlin 2", "a_b-c", "123"])
def test_valid_names(submit, name):
    assert submit(name, 5)["name"] == name.strip()


@pytest.mark.parametrize("score", [1, 10000])
def test_lowest_and_highest_valid_scores(submit, score):
    assert submit("Liam", score)["score"] == score


@pytest.mark.parametrize(
    "body",
    [
        pytest.param({"name": "", "score": 5}, id="empty name"),
        pytest.param({"name": "   ", "score": 5}, id="name is only spaces"),
        pytest.param({"name": "ABCDEFGHIJKLM", "score": 5}, id="13 character name"),
        pytest.param({"name": "Liam!", "score": 5}, id="symbol in name"),
        pytest.param({"name": "Li\nam", "score": 5}, id="new line in name"),
        pytest.param({"name": "José", "score": 5}, id="letter outside A-Z"),
        pytest.param({"name": "a'); DROP--", "score": 5}, id="SQL in name"),
        pytest.param({"name": None, "score": 5}, id="null name"),
        pytest.param({"name": "Liam", "score": 0}, id="score too low"),
        pytest.param({"name": "Liam", "score": -1}, id="negative score"),
        pytest.param({"name": "Liam", "score": 10001}, id="score too high"),
        pytest.param({"name": "Liam", "score": 1.5}, id="decimal score"),
        pytest.param({"name": "Liam", "score": "lots"}, id="text score"),
        pytest.param({"name": "Liam", "score": None}, id="null score"),
        pytest.param({"name": "Liam"}, id="missing score"),
        pytest.param({"score": 5}, id="missing name"),
        pytest.param({}, id="empty body"),
    ],
)
def test_invalid_scores_are_rejected(client, body):
    assert client.post("/scores", json=body).status_code == 422
    assert client.get("/scores").json() == []  # and nothing was saved


# ---------- GET /scores ----------


def test_empty_leaderboard(client):
    response = client.get("/scores")
    assert response.status_code == 200
    assert response.json() == []


def test_highest_score_comes_first(client, submit):
    submit("Mid", 50)
    submit("Top", 90)
    submit("Low", 10)
    assert client.get("/scores").json() == [
        {"rank": 1, "name": "Top", "score": 90},
        {"rank": 2, "name": "Mid", "score": 50},
        {"rank": 3, "name": "Low", "score": 10},
    ]


def test_ties_are_in_the_order_they_were_submitted(client, submit):
    for name in ["First", "Second", "Third"]:
        submit(name, 50)
    rows = client.get("/scores").json()
    assert [(row["rank"], row["name"]) for row in rows] == [(1, "First"), (2, "Second"), (3, "Third")]


def test_the_same_name_can_appear_twice(client, submit):
    submit("Liam", 10)
    submit("Liam", 20)
    assert [row["score"] for row in client.get("/scores").json()] == [20, 10]


def test_both_routes_agree_on_rank(client, submit):
    for score in [30, 10, 30, 20]:
        submit("Other", score)
    saved = submit("Liam", 30)
    row = next(row for row in client.get("/scores").json() if row["name"] == "Liam")
    assert row["rank"] == saved["rank"] == 3


def test_limit(client, submit):
    for score in range(1, 13):
        submit("Liam", score)

    def scores(query=""):
        response = client.get("/scores" + query)
        assert response.status_code == 200, response.text
        return [row["score"] for row in response.json()]

    assert scores() == list(range(12, 2, -1))  # 10 by default
    assert scores("?limit=1") == [12]
    assert len(scores("?limit=100")) == 12


@pytest.mark.parametrize("limit", ["0", "-1", "101", "abc", "1;DROP"])
def test_invalid_limits_are_rejected(client, limit):
    assert client.get("/scores", params={"limit": limit}).status_code == 422
