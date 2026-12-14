#ifndef LEADERBOARD_H
#define LEADERBOARD_H

#include <SDL2/SDL.h>

//Talks to the leaderboard server (see the server folder).
//
//Requests run on a background thread so the game never freezes. When one finishes, an event of
//type leaderboardEvent() is sent to the main loop, with a LeaderboardResult in event.user.data1.
//Whoever handles the event has to free() the result.

#define LEADERBOARD_ROWS 10
#define MAX_NAME 12 //The server doesn't accept longer names

typedef struct {
    int rank;
    char name[MAX_NAME + 1];
    int score;
} LeaderboardRow;

typedef struct {
    int requestId; //Matches what leaderboardFetch or leaderboardSubmit returned
    int ok;        //0 if the server couldn't be reached or sent something unexpected
    int rank;      //Only for a submit: where the score placed
    int rowCount;  //Only for a fetch
    LeaderboardRow rows[LEADERBOARD_ROWS];
} LeaderboardResult;

//serverFile is a text file with the server's address in it
int leaderboardInit(const char *serverFile);
//Cancels anything still running
void leaderboardClose();

Uint32 leaderboardEvent();

//Both return an id for the request, or 0 if it couldn't be started
int leaderboardFetch();
int leaderboardSubmit(const char *name, int score);

#endif
