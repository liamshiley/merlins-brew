#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const int SCALE = 6;
const int INGREDIANT_SCALE = 4;
const int INGREDIANT_COUNT = 5;
const int POTION_COUNT = 3;
const int START_RECAPIE_SIZE = 5;
const int MAX_RECAPIE_SIZE = 8;
const int CUT_OFF = SCREEN_WIDTH/10;
const float MOVEMENT_SPEED = 500.0f;
const float FALLING_SPEED = 250.0f;

#define MAX_INGREDIANTS 64


SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;
SDL_Surface *screenSurface = NULL;

typedef struct {
    SDL_Texture *sprite;
    SDL_Rect boxLocation;
}Cauldron;

typedef struct {
    char *name;
    SDL_Texture *sprite;
    SDL_Rect boxLocation;
    int value;
    int visible;
    double angle;
} Ingrediant;

typedef struct {
    char *name;
    SDL_Texture *sprite;
    SDL_Rect boxLocation;
} Potion;

typedef struct {
    SDL_Texture *sprite;
    SDL_Rect boxLocation;
} BackgroundUI;

typedef struct {
    Ingrediant ingrediantsOnScreen[MAX_INGREDIANTS];
    int numOnScreen;
    int level;
    int current_recapie_size;
    int current_recapie_ammount;
    Ingrediant *currentRecapie;
    float delta_time;
}GameState;

void sdl_close(){
    if(window != NULL){
        SDL_DestroyWindow(window);
        window = NULL;
    }
    if(renderer != NULL){
        SDL_DestroyRenderer(renderer);
        renderer = NULL;
    }
    IMG_Quit();
    SDL_Quit();
}

int get_mouse_display(){
    int x, y;
    SDL_GetGlobalMouseState(&x, &y);
    int displays = SDL_GetNumVideoDisplays();

    for(int i = 0; i < displays; i++){
        SDL_Rect bounds;
        if(SDL_GetDisplayBounds(i, &bounds) != 0){
            continue;
        }
        if(x >= bounds.x && x < bounds.x + bounds.w && y >= bounds.y && y < bounds.y + bounds.h){
            return i;
        }
    }
    return 0;
}

int init(GameState *state){
    if(SDL_Init(SDL_INIT_VIDEO) < 0){
        fprintf(stderr, "SDL could not be initalized. Error: %s\n", SDL_GetError());
        return -1;
    }
    int display = get_mouse_display();
    window = SDL_CreateWindow("Merlin's Brew", SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN);
    //To make it resizeable, uncomment this out:
    // SDL_SetWindowResizable(window, SDL_TRUE);
    if(window == NULL){
        fprintf(stderr, "Window could not be initalized. Error: %s\n", SDL_GetError());
        return -1;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED |SDL_RENDERER_PRESENTVSYNC);
    if(renderer == NULL){
        fprintf(stderr, "Renderer could not be initalized. Error: %s\n", SDL_GetError());
        return -1;

    }
    //Initialize PNG loading
    int imgFlags = IMG_INIT_PNG;
    if(!(IMG_Init(imgFlags) & imgFlags)){
        fprintf(stderr, "SDL_image could not be initalized. Error: %s\n", SDL_GetError());
        return -1;
    }
    screenSurface = SDL_GetWindowSurface(window);
    //Initialize GameState
    state->delta_time = 0.0f;
    state->current_recapie_size = START_RECAPIE_SIZE;
    state->level = 1;
    state->numOnScreen = 0;

    return 0;
}

SDL_Texture *loadTexture(char *path){
    SDL_Texture *newTexture = NULL;

    SDL_Surface *loadedSurface = IMG_Load(path);
    if(loadedSurface == NULL){
        fprintf(stderr, "Unable to load image %s! SDL_image Error: %s\n", path, IMG_GetError());
    } else {
        newTexture = SDL_CreateTextureFromSurface(renderer, loadedSurface);
        if(newTexture == NULL){
            fprintf(stderr, "Unable to optimize image %s! SDL_image Error: %s\n", path, IMG_GetError());
        }
        SDL_FreeSurface(loadedSurface);
    }
    return newTexture;
}


SDL_Surface *loadSurface(char *path){
    SDL_Surface *optimizedSurface = NULL;

    SDL_Surface *loadedSurface = IMG_Load(path);
    if(loadedSurface == NULL){
        fprintf(stderr, "Unable to load image %s! SDL_image Error: %s\n", path, IMG_GetError());
    } else {
        optimizedSurface = SDL_ConvertSurface(loadedSurface, screenSurface->format, 0);
        if(optimizedSurface == NULL){
            fprintf(stderr, "Unable to optimize image %s! SDL_image Error: %s\n", path, IMG_GetError());
        }
        SDL_FreeSurface(loadedSurface);
    }
    return optimizedSurface;
}

//void loadAssets(Cauldron *cauldron, Ingrediant *ingrediants, Potion *potions, BackgroundUI *uis){

int loadAssets(Cauldron *cauldron, Ingrediant *ingrediants){

   //Load Cauldron
    cauldron->sprite = loadTexture("cauldron.png");
    if(cauldron->sprite == NULL){
        return -1;
    }
    int w,h;
    SDL_QueryTexture(cauldron->sprite, NULL, NULL, &w, &h);
    cauldron->boxLocation.w = SCALE * w;
    cauldron->boxLocation.h = SCALE *h;
    cauldron->boxLocation.x = SCREEN_WIDTH/2 - cauldron->boxLocation.w/2;
    cauldron->boxLocation.y = SCREEN_HEIGHT - cauldron->boxLocation.h;

    //Load Ingrediants
    ingrediants[0].name = "Batwing";
    ingrediants[0].sprite = loadTexture("batwing.png");
    SDL_QueryTexture(ingrediants[0].sprite, NULL, NULL, &w, &h);
    ingrediants[0].boxLocation = (SDL_Rect) {0, 0, INGREDIANT_SCALE * w, INGREDIANT_SCALE * h};
    ingrediants[0].value = 0;    
    
    ingrediants[1].name = "Eyeball";
    ingrediants[1].sprite = loadTexture("eyeball.png");
    SDL_QueryTexture(ingrediants[1].sprite, NULL, NULL, &w, &h);
    ingrediants[1].boxLocation = (SDL_Rect) {0, 0, INGREDIANT_SCALE * w, INGREDIANT_SCALE * h};
    ingrediants[1].value = 1;    

    ingrediants[2].name = "Fly";
    ingrediants[2].sprite = loadTexture("fly.png");
    SDL_QueryTexture(ingrediants[2].sprite, NULL, NULL, &w, &h);
    ingrediants[2].boxLocation = (SDL_Rect) {0, 0, INGREDIANT_SCALE * w, INGREDIANT_SCALE * h};
    ingrediants[2].value = 2;    

    ingrediants[3].name = "Hairball"; 
    ingrediants[3].sprite = loadTexture("hairball.png");
    SDL_QueryTexture(ingrediants[3].sprite, NULL, NULL, &w, &h);
    ingrediants[3].boxLocation = (SDL_Rect) {0, 0, INGREDIANT_SCALE * w, INGREDIANT_SCALE * h};
    ingrediants[3].value = 3;    

    ingrediants[4].name = "Mushroom";
    ingrediants[4].sprite = loadTexture("mushroom.png");
    SDL_QueryTexture(ingrediants[4].sprite, NULL, NULL, &w, &h);
    ingrediants[4].boxLocation = (SDL_Rect) {0, 0, INGREDIANT_SCALE * w, INGREDIANT_SCALE * h};
    ingrediants[4].value = 4;    

    return 1;

}

Ingrediant spawnRandItem(Ingrediant *ingrediants){
    //Choose ingrediant
    int min = 0;
    int max = 4;
    int randomNum = (rand() % (max - min + 1)) + min;
    Ingrediant newItem = ingrediants[randomNum];
     
    min = CUT_OFF;
    max = SCREEN_WIDTH - newItem.boxLocation.w;
    randomNum = (rand() % (max - min + 1)) + min;
    newItem.boxLocation.x = randomNum;
    newItem.boxLocation.y = 0;
    newItem.visible = 0;
    newItem.angle = 0.0f;
    return newItem;
}

Ingrediant spawnItem(Ingrediant *ingrediants, int num){
    Ingrediant newItem = ingrediants[num];
    newItem.name = ingrediants[num].name;
    return newItem;
}

void moveCauldron(Cauldron *cauldron, int direction, float delta_time){
    float distance_to_move = MOVEMENT_SPEED * delta_time;
    
    if(direction == -1){
        cauldron->boxLocation.x -= distance_to_move; 
        if(cauldron->boxLocation.x < CUT_OFF){
            cauldron->boxLocation.x = CUT_OFF;
        }
    } else if (direction == 1){
        cauldron->boxLocation.x += distance_to_move; 
        float right_edge = SCREEN_WIDTH - cauldron->boxLocation.w;
        if(cauldron->boxLocation.x > right_edge){
            cauldron->boxLocation.x = right_edge;
        }
    }
}

void itemFalling(Ingrediant *ingrediant, float delta_time){
    float distance_to_move = FALLING_SPEED * delta_time;
    double angle = ingrediant->angle + 2.5f;
    ingrediant->angle += 2.5f;
    SDL_Point center;
    center.x = ingrediant->boxLocation.w / 2;
    center.y = ingrediant->boxLocation.h / 2;
    SDL_RenderCopyEx(renderer, ingrediant->sprite, NULL, &ingrediant->boxLocation, angle, &center, SDL_FLIP_NONE);
    ingrediant->boxLocation.y += distance_to_move;
}


void shrinkRecapieArray(GameState *state){
    int k = 0;
    for(int i = 0; i < state->current_recapie_size - state->current_recapie_ammount; i++){
        if(state->currentRecapie[i].visible == 0){
            state->currentRecapie[k] = state->currentRecapie[i];
            k++;
        }
    }
}



void shrinkArray(GameState *state){
    int k = 0;
    for(int i = 0; i < state->numOnScreen; i++){
        if(state->ingrediantsOnScreen[i].visible == 0){
            state->ingrediantsOnScreen[k] = state->ingrediantsOnScreen[i];
            k++;
        }
    }
    state->numOnScreen = k;
}

void checkCol(GameState *state, int index){
    int startIndex = state->current_recapie_ammount;
    printf("StartIndex for currentRecapie: %d\n", state->current_recapie_ammount);
    if(state->ingrediantsOnScreen[index].value == state->currentRecapie[startIndex].value){ 
        state->current_recapie_ammount++;
    }
}



int main(){  
    srand(time(NULL));
    GameState state;
    if(init(&state) != 0){
        sdl_close();
        return -1;
    }
    Cauldron cauldron;
    Ingrediant ingrediants[INGREDIANT_COUNT];
    if(loadAssets(&cauldron, ingrediants) == -1){
        sdl_close();
        return -1;
    }
    float timeToSpawn = 1.2f;
    int quit = -1;
    SDL_Event e;
    Uint64 last_time = SDL_GetPerformanceCounter();
    //Spawn ONE random item on screen

    state.current_recapie_ammount = state.current_recapie_size;
    //Main Event loop
    while(quit != 0){
        while(SDL_PollEvent(&e) != 0){
            if(e.type == SDL_QUIT){
                quit = 0;
            }
        }
        
        //Calculate delta time, track time between frames
        Uint64 current_time = SDL_GetPerformanceCounter();
        state.delta_time = (float)(current_time - last_time) / (float)SDL_GetPerformanceFrequency();
        if(state.delta_time > 0.05f){
            state.delta_time = 0.05f;
        }
        last_time = current_time;
        timeToSpawn -= state.delta_time;
        if(timeToSpawn <= 0.0f){
            state.ingrediantsOnScreen[state.numOnScreen] = spawnRandItem(ingrediants);
            state.numOnScreen++;
            timeToSpawn = 1.2f;
        }
        const Uint8* currentKeyStates = SDL_GetKeyboardState(NULL);
        if(currentKeyStates[SDL_SCANCODE_LEFT]){
            moveCauldron(&cauldron ,-1, state.delta_time);
        } else if(currentKeyStates[SDL_SCANCODE_RIGHT]){
             moveCauldron(&cauldron ,1, state.delta_time);
        }

        //Sets background color to a dark green
        SDL_SetRenderDrawColor(renderer, 0xF5, 0xD2, 0xBE, 1);
        SDL_RenderClear(renderer);
        
        //Render texture to screen
        //Render Cauldron
        SDL_RenderCopy(renderer, cauldron.sprite, NULL, &cauldron.boxLocation);

        //Render and move all ingrediants
        int loopNum = state.numOnScreen;
        for(int i = 0; i < loopNum; i++){
            itemFalling(&state.ingrediantsOnScreen[i], state.delta_time);
            if(state.ingrediantsOnScreen[i].boxLocation.y > SCREEN_HEIGHT){
               state.ingrediantsOnScreen[i].visible = 1;
               //Horrible if statement
            } else if((state.ingrediantsOnScreen[i].boxLocation.y + state.ingrediantsOnScreen[i].boxLocation.h > cauldron.boxLocation.y && 
                        state.ingrediantsOnScreen[i].boxLocation.y + state.ingrediantsOnScreen[i].boxLocation.h < (cauldron.boxLocation.y + cauldron.boxLocation.h)) && 
                    ((state.ingrediantsOnScreen[i].boxLocation.x + state.ingrediantsOnScreen[i].boxLocation.w  > cauldron.boxLocation.x && 
                      state.ingrediantsOnScreen[i].boxLocation.x + state.ingrediantsOnScreen[i].boxLocation.w < (cauldron.boxLocation.x + cauldron.boxLocation.w)) || 
                     (state.ingrediantsOnScreen[i].boxLocation.x > cauldron.boxLocation.x && state.ingrediantsOnScreen[i].boxLocation.x < (cauldron.boxLocation.x + cauldron.boxLocation.w)) )){
                state.ingrediantsOnScreen[i].visible = 1;
                checkCol(&state, i);
                
            }
        }
        shrinkArray(&state);
        //Gen a new ingrediant list
        if(state.current_recapie_ammount == state.current_recapie_size){
            state.currentRecapie = malloc(sizeof(Ingrediant) * state.current_recapie_size);
            printf("current recapie size = %d\n", state.current_recapie_size);
            int padding = 10; int maxH = 0;
	    for(int i = 0; i < INGREDIANT_COUNT; i++){
		if(ingrediants[i].boxLocation.h > maxH){
			maxH= ingrediants[i].boxLocation.h;
		}
	    }
	    int totalHeight = state.current_recapie_size * maxH + (state.current_recapie_size - 1) * padding;
	    //StartY based on the current recapie size
	    int startY = (SCREEN_HEIGHT - totalHeight) / 2;
	    for(int i = 0; i < state.current_recapie_size; i++){
                state.currentRecapie[i] = spawnRandItem(ingrediants);
                //Starting x
                state.currentRecapie[i].boxLocation.x = CUT_OFF/2 - state.currentRecapie[i].boxLocation.w/2;
                //Padding between items
                state.currentRecapie[i].boxLocation.y = startY + i * (maxH + padding);
                printf("%s\n", state.currentRecapie[i].name);
            }
            state.current_recapie_ammount = 0;
        }
        //Draw UI
        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0);
        SDL_Rect seperator = {CUT_OFF, 0, 5, SCREEN_HEIGHT};
        SDL_RenderFillRect(renderer, &seperator);
        //Redner ingrediant list
        for(int i = state.current_recapie_ammount; i < state.current_recapie_size; i++){
            SDL_RenderCopy(renderer, state.currentRecapie[i].sprite, NULL, &state.currentRecapie[i].boxLocation);
        }
        //HIT BOXES:
        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 1);
        SDL_RenderDrawRect(renderer,&cauldron.boxLocation);
        
        //Renders everything in the present renderer
        SDL_RenderPresent(renderer);
        SDL_Delay(16);
    }
    for(int i = 0; i < INGREDIANT_COUNT; i++){
        SDL_DestroyTexture(ingrediants[i].sprite);
        ingrediants[i].sprite = NULL;
    }
    SDL_DestroyTexture(cauldron.sprite);
    cauldron.sprite = NULL;
    sdl_close();
    return 0;
}
