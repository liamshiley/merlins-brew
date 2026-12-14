#include "leaderboard.h"
#include <cjson/cJSON.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_SERVER "http://127.0.0.1:8000"
#define CONNECT_TIMEOUT 3L //Seconds
#define TOTAL_TIMEOUT 5L
#define MAX_RESPONSE (64 * 1024)

//Everything a thread needs. Each thread has its own, so they never share data.
typedef struct {
    int id;
    int isSubmit;
    char name[MAX_NAME + 1];
    int score;
} Request;

typedef struct {
    char *data;
    size_t size;
} Response;

static char server[256] = DEFAULT_SERVER;
static Uint32 eventType = 0;
static int lastId = 0;
static SDL_atomic_t activeThreads;
static SDL_atomic_t cancelled;

static void loadServerAddress(const char *serverFile){
    FILE *file = fopen(serverFile, "r");
    if(file == NULL){
        return; //Keep the default
    }
    char line[sizeof(server)];
    if(fgets(line, sizeof(line), file) != NULL){
        line[strcspn(line, " \t\r\n")] = '\0';
        size_t length = strlen(line);
        while(length > 0 && line[length - 1] == '/'){
            line[--length] = '\0';
        }
        if(length > 0){
            snprintf(server, sizeof(server), "%s", line);
        }
    }
    fclose(file);
}

int leaderboardInit(const char *serverFile){
    loadServerAddress(serverFile);
    SDL_AtomicSet(&activeThreads, 0);
    SDL_AtomicSet(&cancelled, 0);
    Uint32 type = SDL_RegisterEvents(1);
    if(type == (Uint32)-1 || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK){
        return -1;
    }
    eventType = type;
    return 0;
}

Uint32 leaderboardEvent(){
    return eventType;
}

void leaderboardClose(){
    if(eventType == 0){
        return;
    }
    SDL_AtomicSet(&cancelled, 1);
    //Requests notice they were cancelled within about a second
    Uint32 start = SDL_GetTicks();
    while(SDL_AtomicGet(&activeThreads) > 0 && SDL_GetTicks() - start < (TOTAL_TIMEOUT + 1) * 1000){
        SDL_Delay(10);
    }
    SDL_Event e;
    while(SDL_PeepEvents(&e, 1, SDL_GETEVENT, eventType, eventType) > 0){
        free(e.user.data1);
    }
    if(SDL_AtomicGet(&activeThreads) == 0){
        curl_global_cleanup();
    }
    eventType = 0;
}

// ---------- Runs on the background thread ----------

//curl calls this each time part of the reply arrives. Returning less than it gave us stops the request.
static size_t onData(char *data, size_t size, size_t count, void *userData){
    Response *response = userData;
    size_t bytes = size * count;
    if(response->size + bytes > MAX_RESPONSE){
        return 0;
    }
    char *bigger = realloc(response->data, response->size + bytes + 1);
    if(bigger == NULL){
        return 0;
    }
    response->data = bigger;
    memcpy(response->data + response->size, data, bytes);
    response->size += bytes;
    response->data[response->size] = '\0';
    return bytes;
}

//curl calls this regularly while it waits. Returning anything but 0 stops the request.
static int onProgress(void *userData, curl_off_t dlTotal, curl_off_t dlNow, curl_off_t ulTotal, curl_off_t ulNow){
    (void)userData; (void)dlTotal; (void)dlNow; (void)ulTotal; (void)ulNow;
    return SDL_AtomicGet(&cancelled);
}

static int readRank(const cJSON *json, int *rank){
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(json, "rank");
    if(!cJSON_IsNumber(value)){
        return 0;
    }
    *rank = value->valueint;
    return 1;
}

static int readRows(const cJSON *json, LeaderboardResult *result){
    if(!cJSON_IsArray(json)){
        return 0;
    }
    const cJSON *item;
    cJSON_ArrayForEach(item, json){
        if(result->rowCount == LEADERBOARD_ROWS){
            break;
        }
        LeaderboardRow *row = &result->rows[result->rowCount];
        const cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
        const cJSON *score = cJSON_GetObjectItemCaseSensitive(item, "score");
        if(!cJSON_IsString(name) || !cJSON_IsNumber(score) || !readRank(item, &row->rank)){
            return 0;
        }
        snprintf(row->name, sizeof(row->name), "%s", name->valuestring);
        row->score = score->valueint;
        result->rowCount++;
    }
    return 1;
}

//Sends the request and fills in the result. Returns 1 if it worked.
static int sendRequest(const Request *request, LeaderboardResult *result){
    CURL *curl = curl_easy_init();
    if(curl == NULL){
        return 0;
    }
    char url[sizeof(server) + 32];
    Response response = {NULL, 0};
    struct curl_slist *headers = NULL;
    char *body = NULL;

    if(request->isSubmit){
        snprintf(url, sizeof(url), "%s/scores", server);
        cJSON *json = cJSON_CreateObject();
        cJSON_AddStringToObject(json, "name", request->name);
        cJSON_AddNumberToObject(json, "score", request->score);
        body = cJSON_PrintUnformatted(json);
        cJSON_Delete(json);
        headers = curl_slist_append(headers, "Content-Type: application/json");
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
        curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body ? body : "");
    } else {
        snprintf(url, sizeof(url), "%s/scores?limit=%d", server, LEADERBOARD_ROWS);
    }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L); //Needed when using threads
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, CONNECT_TIMEOUT);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, TOTAL_TIMEOUT);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, onData);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, onProgress);
    //Use the certificates built into Windows, so an https server works on any PC
    curl_easy_setopt(curl, CURLOPT_SSL_OPTIONS, (long)CURLSSLOPT_NATIVE_CA);

    int ok = 0;
    long status = 0;
    CURLcode error = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    if(error != CURLE_OK){
        fprintf(stderr, "Leaderboard request failed: %s\n", curl_easy_strerror(error));
    } else if(status != (request->isSubmit ? 201 : 200)){
        fprintf(stderr, "Leaderboard server replied with %ld: %s\n", status, response.data ? response.data : "");
    } else if(response.data != NULL){
        cJSON *json = cJSON_Parse(response.data);
        ok = request->isSubmit ? readRank(json, &result->rank) : readRows(json, result);
        if(!ok){
            fprintf(stderr, "Leaderboard server sent something unexpected\n");
        }
        cJSON_Delete(json);
    }

    cJSON_free(body);
    curl_slist_free_all(headers);
    free(response.data);
    curl_easy_cleanup(curl);
    return ok;
}

static int requestThread(void *data){
    Request *request = data;
    LeaderboardResult *result = calloc(1, sizeof(LeaderboardResult));
    if(result != NULL){
        result->requestId = request->id;
        result->ok = sendRequest(request, result);

        SDL_Event e;
        SDL_zero(e);
        e.type = eventType;
        e.user.data1 = result;
        if(SDL_PushEvent(&e) != 1){
            free(result);
        }
    }
    free(request);
    SDL_AtomicAdd(&activeThreads, -1);
    return 0;
}

// ---------- Runs on the main thread ----------

static int startRequest(Request request){
    if(eventType == 0){
        return 0;
    }
    Request *copy = malloc(sizeof(Request));
    if(copy == NULL){
        return 0;
    }
    request.id = ++lastId;
    *copy = request;
    SDL_AtomicAdd(&activeThreads, 1);
    SDL_Thread *thread = SDL_CreateThread(requestThread, "leaderboard", copy);
    if(thread == NULL){
        SDL_AtomicAdd(&activeThreads, -1);
        free(copy);
        return 0;
    }
    SDL_DetachThread(thread); //It cleans up after itself
    return request.id;
}

int leaderboardFetch(){
    Request request = {0};
    return startRequest(request);
}

int leaderboardSubmit(const char *name, int score){
    Request request = {0};
    request.isSubmit = 1;
    request.score = score;
    snprintf(request.name, sizeof(request.name), "%s", name);
    return startRequest(request);
}
