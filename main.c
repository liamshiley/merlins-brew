#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "leaderboard.h"

const int SCREEN_WIDTH = 1280;
const int SCREEN_HEIGHT = 720;
const int SCALE = 6;
const int INGREDIENT_SCALE = 4;
const int POTION_COUNT = 3;
const int START_RECIPE_SIZE = 5;
const int CUT_OFF = SCREEN_WIDTH/10;
const float MOVEMENT_SPEED = 500.0f;
const float FALLING_SPEED = 250.0f;

//Layout of the panel on the left
const int HEART_SCALE = 2;
const int HEART_GAP = 5;
const int HEART_TOP = 14;
const int LIST_TOP = 56;
const int LIST_BOTTOM = 656;
const int SLOT_SIZE = 24; //Unscaled size of the selected frame, the biggest thing in a slot

//Difficulty: every few recipes the level goes up, and ingredients spawn more often
const float SPAWN_TIME = 1.2f;          //Seconds between ingredients at level 1
const float SPAWN_TIME_STEP = 0.1f;     //How much faster each level is
const float MIN_SPAWN_TIME = 0.4f;      //It never gets faster than this
const int RECIPES_PER_LEVEL = 3;

#define MAX_INGREDIENTS 64
#define MAX_RECIPE_SIZE 8
#define MAX_HEALTH 3
#define INGREDIENT_COUNT 5


SDL_Window *window = NULL;
SDL_Renderer *renderer = NULL;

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
} Ingredient;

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
    Ingredient ingredientsOnScreen[MAX_INGREDIENTS];
    int numOnScreen;
    int level;
    int current_recipe_size;
    int current_recipe_amount;
    Ingredient currentRecipe[MAX_RECIPE_SIZE];
    int health;
    int recipesCompleted;
    float timeToSpawn;
    float delta_time;
}GameState;

typedef struct {
    SDL_Texture *textBox;
    SDL_Texture *itemFrame;
    SDL_Texture *itemFrameSelected;
    SDL_Texture *heartFull;
    SDL_Texture *heartEmpty;
    TTF_Font *titleFont;
    TTF_Font *buttonFont;
    TTF_Font *rowFont;
    TTF_Font *smallFont;
} UIAssets;

typedef struct {
    SDL_Rect boxLocation;
    const char *text;
} Button;

//Every screen in the game. See STATES near the bottom for how to add one.
typedef enum { STATE_TITLE, STATE_GAMEPLAY, STATE_RETRY, STATE_LEADERBOARD, STATE_COUNT } StateId;

//Where a request to the leaderboard server is up to
typedef enum { REQUEST_NONE, REQUEST_WAITING, REQUEST_DONE, REQUEST_FAILED } RequestStatus;

typedef struct {
    StateId currentState;
    StateId nextState;
    int stateChanged;
    int running;
    GameState state;
    Cauldron cauldron;
    Ingredient ingredients[INGREDIENT_COUNT];
    UIAssets ui;

    //Submitting a score
    char playerName[MAX_NAME + 1];
    RequestStatus submitStatus;
    int submitId;
    int submitRank;

    //The leaderboard screen
    RequestStatus fetchStatus;
    int fetchId;
    LeaderboardResult leaderboard;
    StateId leaderboardFrom; //The screen that Back goes to
} Game;

//What a state does. Any of these can be NULL if the state doesn't need it.
typedef struct {
    void (*enter)(Game *game);                     //Runs once when switching to the state
    void (*handleEvent)(Game *game, SDL_Event *e); //Runs for every event (clicks, key presses)
    void (*update)(Game *game);                    //Runs every frame: movement and rules
    void (*render)(Game *game);                    //Runs every frame: drawing only
    void (*exit)(Game *game);                      //Runs once when switching away from the state
} StateHandlers;

//The switch happens at the end of the frame, so a state never changes halfway through an update
void changeState(Game *game, StateId next){
    game->nextState = next;
    game->stateChanged = 1;
}

void sdl_close(){
    if(renderer != NULL){
        SDL_DestroyRenderer(renderer);
        renderer = NULL;
    }
    if(window != NULL){
        SDL_DestroyWindow(window);
        window = NULL;
    }
    TTF_Quit();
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

int init(){
    if(SDL_Init(SDL_INIT_VIDEO) < 0){
        fprintf(stderr, "SDL could not be initialized. Error: %s\n", SDL_GetError());
        return -1;
    }
#ifdef _WIN32
    //Screen recorders and overlays can still be using this when SDL unloads it, which crashes the game
    //as it closes. Loading it once ourselves keeps it around until the very end.
    SDL_LoadObject("d3d11.dll");
#endif
    int display = get_mouse_display();
    window = SDL_CreateWindow("Merlin's Brew", SDL_WINDOWPOS_CENTERED_DISPLAY(display), SDL_WINDOWPOS_CENTERED, SCREEN_WIDTH, SCREEN_HEIGHT, SDL_WINDOW_SHOWN);
    //To make it resizeable, uncomment this out:
    // SDL_SetWindowResizable(window, SDL_TRUE);
    if(window == NULL){
        fprintf(stderr, "Window could not be initialized. Error: %s\n", SDL_GetError());
        return -1;
    }
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED |SDL_RENDERER_PRESENTVSYNC);
    if(renderer == NULL){
        fprintf(stderr, "Renderer could not be initialized. Error: %s\n", SDL_GetError());
        return -1;

    }
    //Initialize PNG loading
    int imgFlags = IMG_INIT_PNG;
    if(!(IMG_Init(imgFlags) & imgFlags)){
        fprintf(stderr, "SDL_image could not be initialized. Error: %s\n", SDL_GetError());
        return -1;
    }
    //Initialize font loading
    if(TTF_Init() != 0){
        fprintf(stderr, "SDL_ttf could not be initialized. Error: %s\n", TTF_GetError());
        return -1;
    }

    return 0;
}

//Look for files next to the exe, not in the folder it was launched from
void assetPath(char *fullPath, size_t size, const char *path){
    char *basePath = SDL_GetBasePath();
    snprintf(fullPath, size, "%s%s", basePath ? basePath : "", path);
    SDL_free(basePath);
}

//Shows a popup, because there is no console to read when the game is opened with a double click
void assetError(const char *path, const char *error){
    static int alreadyShown = 0;
    char message[2048];
    snprintf(message, sizeof(message), "Unable to load %s\n\n%s", path, error);
    fprintf(stderr, "%s\n", message);
    if(!alreadyShown){
        alreadyShown = 1;
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Merlin's Brew", message, window);
    }
}

TTF_Font *loadFont(const char *path, int size){
    char fullPath[1024];
    assetPath(fullPath, sizeof(fullPath), path);
    TTF_Font *font = TTF_OpenFont(fullPath, size);
    if(font == NULL){
        assetError(path, TTF_GetError());
    }
    return font;
}

SDL_Texture *loadTexture(const char *path){
    SDL_Texture *newTexture = NULL;

    char fullPath[1024];
    assetPath(fullPath, sizeof(fullPath), path);

    SDL_Surface *loadedSurface = IMG_Load(fullPath);
    if(loadedSurface == NULL){
        assetError(path, IMG_GetError());
    } else {
        newTexture = SDL_CreateTextureFromSurface(renderer, loadedSurface);
        if(newTexture == NULL){
            assetError(path, SDL_GetError());
        }
        SDL_FreeSurface(loadedSurface);
    }
    return newTexture;
}


//void loadAssets(Cauldron *cauldron, Ingredient *ingredients, Potion *potions, BackgroundUI *uis){

int loadAssets(Cauldron *cauldron, Ingredient *ingredients, UIAssets *ui){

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

    //Load Ingredients
    ingredients[0].name = "Batwing";
    ingredients[0].sprite = loadTexture("batwing.png");
    SDL_QueryTexture(ingredients[0].sprite, NULL, NULL, &w, &h);
    ingredients[0].boxLocation = (SDL_Rect) {0, 0, INGREDIENT_SCALE * w, INGREDIENT_SCALE * h};
    ingredients[0].value = 0;    
    
    ingredients[1].name = "Eyeball";
    ingredients[1].sprite = loadTexture("eyeball.png");
    SDL_QueryTexture(ingredients[1].sprite, NULL, NULL, &w, &h);
    ingredients[1].boxLocation = (SDL_Rect) {0, 0, INGREDIENT_SCALE * w, INGREDIENT_SCALE * h};
    ingredients[1].value = 1;    

    ingredients[2].name = "Fly";
    ingredients[2].sprite = loadTexture("fly.png");
    SDL_QueryTexture(ingredients[2].sprite, NULL, NULL, &w, &h);
    ingredients[2].boxLocation = (SDL_Rect) {0, 0, INGREDIENT_SCALE * w, INGREDIENT_SCALE * h};
    ingredients[2].value = 2;    

    ingredients[3].name = "Hairball"; 
    ingredients[3].sprite = loadTexture("hairball.png");
    SDL_QueryTexture(ingredients[3].sprite, NULL, NULL, &w, &h);
    ingredients[3].boxLocation = (SDL_Rect) {0, 0, INGREDIENT_SCALE * w, INGREDIENT_SCALE * h};
    ingredients[3].value = 3;    

    ingredients[4].name = "Mushroom";
    ingredients[4].sprite = loadTexture("mushroom.png");
    SDL_QueryTexture(ingredients[4].sprite, NULL, NULL, &w, &h);
    ingredients[4].boxLocation = (SDL_Rect) {0, 0, INGREDIENT_SCALE * w, INGREDIENT_SCALE * h};
    ingredients[4].value = 4;    

    for(int i = 0; i < INGREDIENT_COUNT; i++){
        if(ingredients[i].sprite == NULL){
            return -1;
        }
    }

    //Load UI
    ui->textBox = loadTexture("text_box.png");
    ui->itemFrame = loadTexture("item_frame.png");
    ui->itemFrameSelected = loadTexture("item_frame_selected.png");
    ui->heartFull = loadTexture("heart_full.png");
    ui->heartEmpty = loadTexture("heart_empty.png");
    if(!ui->textBox || !ui->itemFrame || !ui->itemFrameSelected || !ui->heartFull || !ui->heartEmpty){
        return -1;
    }
    ui->titleFont = loadFont("ENDOR___.ttf", 90);
    ui->buttonFont = loadFont("ENDOR___.ttf", 48);
    ui->rowFont = loadFont("ENDOR___.ttf", 27);
    ui->smallFont = loadFont("ENDOR___.ttf", 22);
    if(!ui->titleFont || !ui->buttonFont || !ui->rowFont || !ui->smallFont){
        return -1;
    }

    return 1;

}

void freeAssets(Game *game){
    for(int i = 0; i < INGREDIENT_COUNT; i++){
        SDL_DestroyTexture(game->ingredients[i].sprite);
    }
    SDL_DestroyTexture(game->cauldron.sprite);
    SDL_DestroyTexture(game->ui.textBox);
    SDL_DestroyTexture(game->ui.itemFrame);
    SDL_DestroyTexture(game->ui.itemFrameSelected);
    SDL_DestroyTexture(game->ui.heartFull);
    SDL_DestroyTexture(game->ui.heartEmpty);
    if(game->ui.titleFont) TTF_CloseFont(game->ui.titleFont);
    if(game->ui.buttonFont) TTF_CloseFont(game->ui.buttonFont);
    if(game->ui.rowFont) TTF_CloseFont(game->ui.rowFont);
    if(game->ui.smallFont) TTF_CloseFont(game->ui.smallFont);
}

Ingredient spawnRandItem(Ingredient *ingredients){
    //Choose ingredient
    int min = 0;
    int max = 4;
    int randomNum = (rand() % (max - min + 1)) + min;
    Ingredient newItem = ingredients[randomNum];
     
    min = CUT_OFF;
    max = SCREEN_WIDTH - newItem.boxLocation.w;
    randomNum = (rand() % (max - min + 1)) + min;
    newItem.boxLocation.x = randomNum;
    newItem.boxLocation.y = 0;
    newItem.visible = 0;
    newItem.angle = 0.0f;
    return newItem;
}

Ingredient spawnItem(Ingredient *ingredients, int num){
    Ingredient newItem = ingredients[num];
    newItem.name = ingredients[num].name;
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

void itemFalling(Ingredient *ingredient, float delta_time){
    ingredient->angle += 2.5f;
    ingredient->boxLocation.y += FALLING_SPEED * delta_time;
}

void drawFallingItem(Ingredient *ingredient){
    SDL_Point center;
    center.x = ingredient->boxLocation.w / 2;
    center.y = ingredient->boxLocation.h / 2;
    SDL_RenderCopyEx(renderer, ingredient->sprite, NULL, &ingredient->boxLocation, ingredient->angle, &center, SDL_FLIP_NONE);
}

//The bottom of the item is inside the cauldron, and so is its left or right side
int touchesCauldron(SDL_Rect item, SDL_Rect cauldron){
    int bottom = item.y + item.h;
    int left = item.x;
    int right = item.x + item.w;
    int cauldronRight = cauldron.x + cauldron.w;

    int bottomInside = bottom > cauldron.y && bottom < cauldron.y + cauldron.h;
    int leftInside = left > cauldron.x && left < cauldronRight;
    int rightInside = right > cauldron.x && right < cauldronRight;
    return bottomInside && (leftInside || rightInside);
}


void shrinkRecipeArray(GameState *state){
    int k = 0;
    for(int i = 0; i < state->current_recipe_size - state->current_recipe_amount; i++){
        if(state->currentRecipe[i].visible == 0){
            state->currentRecipe[k] = state->currentRecipe[i];
            k++;
        }
    }
}



void shrinkArray(GameState *state){
    int k = 0;
    for(int i = 0; i < state->numOnScreen; i++){
        if(state->ingredientsOnScreen[i].visible == 0){
            state->ingredientsOnScreen[k] = state->ingredientsOnScreen[i];
            k++;
        }
    }
    state->numOnScreen = k;
}

void newRecipe(GameState *state, Ingredient *ingredients){
    printf("current recipe size = %d\n", state->current_recipe_size);
    for(int i = 0; i < state->current_recipe_size; i++){
        state->currentRecipe[i] = spawnRandItem(ingredients);
        printf("%s\n", state->currentRecipe[i].name);
    }
    state->current_recipe_amount = 0;
}

//Seconds between ingredients at the current level
float spawnTime(GameState *state){
    float time = SPAWN_TIME - (state->level - 1) * SPAWN_TIME_STEP;
    return time > MIN_SPAWN_TIME ? time : MIN_SPAWN_TIME;
}

void checkCol(Game *game, int index){
    GameState *state = &game->state;
    Ingredient *wanted = &state->currentRecipe[state->current_recipe_amount];

    if(state->ingredientsOnScreen[index].value == wanted->value){
        state->current_recipe_amount++;
        if(state->current_recipe_amount == state->current_recipe_size){
            state->recipesCompleted++;
            state->level = 1 + state->recipesCompleted / RECIPES_PER_LEVEL;
            newRecipe(state, game->ingredients);
        }
    } else {
        state->health--;
        if(state->health <= 0){
            changeState(game, STATE_RETRY);
        }
    }
}

// ---------- UI ----------

//Finds the first and last rows of a text surface that have something drawn on them
void findInk(SDL_Surface *surface, int *top, int *bottom){
    *top = surface->h;
    *bottom = 0;
    for(int y = 0; y < surface->h; y++){
        Uint32 *row = (Uint32 *)((Uint8 *)surface->pixels + y * surface->pitch);
        for(int x = 0; x < surface->w; x++){
            if(row[x] & surface->format->Amask){
                if(y < *top) *top = y;
                *bottom = y + 1;
                break;
            }
        }
    }
    if(*bottom == 0){ //Nothing was drawn, use the whole surface
        *top = 0;
        *bottom = surface->h;
    }
}

const int BOX_BORDER = 4; //Covers the frame and the rivets in the corners of text_box.png
const SDL_Color TEXT_COLOR = {0x66, 0x39, 0x31, 0xFF};

//Draws text_box.png at any size. Only the middle is stretched, so the pixel border stays crisp.
void drawBox(UIAssets *ui, SDL_Rect box, int scale){
    int imgW, imgH;
    SDL_QueryTexture(ui->textBox, NULL, NULL, &imgW, &imgH);
    int border = BOX_BORDER;
    int edge = border * scale;

    int srcX[] = {0, border, imgW - border}, srcW[] = {border, imgW - 2 * border, border};
    int srcY[] = {0, border, imgH - border}, srcH[] = {border, imgH - 2 * border, border};
    int dstX[] = {box.x, box.x + edge, box.x + box.w - edge}, dstW[] = {edge, box.w - 2 * edge, edge};
    int dstY[] = {box.y, box.y + edge, box.y + box.h - edge}, dstH[] = {edge, box.h - 2 * edge, edge};
    for(int row = 0; row < 3; row++){
        for(int col = 0; col < 3; col++){
            SDL_Rect src = {srcX[col], srcY[row], srcW[col], srcH[row]};
            SDL_Rect dst = {dstX[col], dstY[row], dstW[col], dstH[row]};
            SDL_RenderCopy(renderer, ui->textBox, &src, &dst);
        }
    }
}

//Draws a box with text in the middle. The text is shrunk if it is too big for the box.
void drawTextBox(UIAssets *ui, SDL_Rect box, const char *text, TTF_Font *font){
    int imgH;
    SDL_QueryTexture(ui->textBox, NULL, NULL, NULL, &imgH);
    int scale = box.h / imgH > 0 ? box.h / imgH : 1;
    int edge = BOX_BORDER * scale;
    drawBox(ui, box, scale);

    SDL_Surface *surface = TTF_RenderText_Blended(font, text, TEXT_COLOR);
    if(surface == NULL){
        return;
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);

    //Endor has uneven empty space above and below, so fit and center only the part that was drawn on
    int top, bottom;
    findInk(surface, &top, &bottom);
    int inkHeight = bottom - top;
    int maxWidth = box.w - 2 * edge;
    int maxHeight = box.h - 5 * scale;
    float shrink = 1.0f;
    if(surface->w > maxWidth){
        shrink = (float)maxWidth / surface->w;
    }
    if(inkHeight * shrink > maxHeight){
        shrink = (float)maxHeight / inkHeight;
    }

    SDL_Rect dst;
    dst.w = surface->w * shrink;
    dst.h = surface->h * shrink;
    dst.x = box.x + (box.w - dst.w) / 2;
    dst.y = box.y + box.h / 2 - (top + bottom) / 2.0f * shrink;
    SDL_RenderCopy(renderer, texture, NULL, &dst);
    SDL_DestroyTexture(texture);
    SDL_FreeSurface(surface);
}

typedef enum { ALIGN_LEFT, ALIGN_RIGHT } Align;

//Draws text without a box. Letters sit on the line at y, so text next to each other lines up.
//The text is shrunk if it is wider than maxWidth.
void drawTextLine(const char *text, TTF_Font *font, int x, int y, int maxWidth, Align align){
    SDL_Surface *surface = TTF_RenderText_Blended(font, text, TEXT_COLOR);
    if(surface == NULL){
        return;
    }
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_SetTextureScaleMode(texture, SDL_ScaleModeLinear);
    float shrink = surface->w > maxWidth ? (float)maxWidth / surface->w : 1.0f;
    SDL_Rect dst;
    dst.w = surface->w * shrink;
    dst.h = surface->h * shrink;
    dst.x = align == ALIGN_RIGHT ? x - dst.w : x;
    dst.y = y - TTF_FontAscent(font) * shrink;
    SDL_RenderCopy(renderer, texture, NULL, &dst);
    SDL_DestroyTexture(texture);
    SDL_FreeSurface(surface);
}

void drawButton(UIAssets *ui, const Button *button){
    SDL_Point mouse;
    SDL_GetMouseState(&mouse.x, &mouse.y);
    if(SDL_PointInRect(&mouse, &button->boxLocation)){
        SDL_SetTextureColorMod(ui->textBox, 0xFF, 0xD0, 0x90);
    }
    drawTextBox(ui, button->boxLocation, button->text, ui->buttonFont);
    SDL_SetTextureColorMod(ui->textBox, 0xFF, 0xFF, 0xFF);
}

int buttonClicked(const Button *button, SDL_Event *e){
    if(e->type != SDL_MOUSEBUTTONDOWN || e->button.button != SDL_BUTTON_LEFT){
        return 0;
    }
    SDL_Point mouse = {e->button.x, e->button.y};
    return SDL_PointInRect(&mouse, &button->boxLocation);
}

//Draws a sprite at a multiple of its real size, centered on a point
void drawCentered(SDL_Texture *sprite, int centerX, int centerY, int scale){
    SDL_Rect dst;
    SDL_QueryTexture(sprite, NULL, NULL, &dst.w, &dst.h);
    dst.w *= scale;
    dst.h *= scale;
    dst.x = centerX - dst.w / 2;
    dst.y = centerY - dst.h / 2;
    SDL_RenderCopy(renderer, sprite, NULL, &dst);
}

void drawHealth(UIAssets *ui, int health){
    int w, h;
    SDL_QueryTexture(ui->heartFull, NULL, NULL, &w, &h);
    w *= HEART_SCALE;
    h *= HEART_SCALE;
    int startX = (CUT_OFF - (MAX_HEALTH * w + (MAX_HEALTH - 1) * HEART_GAP)) / 2;
    for(int i = 0; i < MAX_HEALTH; i++){
        SDL_Rect heart = {startX + i * (w + HEART_GAP), HEART_TOP, w, h};
        SDL_RenderCopy(renderer, i < health ? ui->heartFull : ui->heartEmpty, NULL, &heart);
    }
}

void drawRecipe(UIAssets *ui, GameState *state){
    //Use the biggest scale that still fits every slot
    int scale = (LIST_BOTTOM - LIST_TOP) / (state->current_recipe_size * SLOT_SIZE);
    if(scale > INGREDIENT_SCALE){
        scale = INGREDIENT_SCALE;
    }
    int slot = SLOT_SIZE * scale;
    int startY = (LIST_TOP + LIST_BOTTOM - state->current_recipe_size * slot) / 2;

    for(int i = 0; i < state->current_recipe_size; i++){
        int centerX = CUT_OFF / 2;
        int centerY = startY + i * slot + slot / 2;
        int selected = i == state->current_recipe_amount;
        drawCentered(selected ? ui->itemFrameSelected : ui->itemFrame, centerX, centerY, scale);
        //Items that were already caught leave an empty frame behind
        if(i >= state->current_recipe_amount){
            drawCentered(state->currentRecipe[i].sprite, centerX, centerY, scale);
        }
    }
}

//Opens the leaderboard, and remembers which screen to go back to
void openLeaderboard(Game *game){
    game->leaderboardFrom = game->currentState;
    changeState(game, STATE_LEADERBOARD);
}

// ---------- Title state ----------

static const SDL_Rect TITLE_BOX = {290, 50, 700, 208};
static const Button PLAY_BUTTON = {{460, 300, 360, 96}, "Play"};
static const Button TITLE_LEADERBOARD_BUTTON = {{460, 420, 360, 96}, "Leaderboard"};
static const Button TITLE_QUIT_BUTTON = {{460, 540, 360, 96}, "Quit"};

void titleEvent(Game *game, SDL_Event *e){
    if(buttonClicked(&PLAY_BUTTON, e)){
        changeState(game, STATE_GAMEPLAY);
    } else if(buttonClicked(&TITLE_LEADERBOARD_BUTTON, e)){
        openLeaderboard(game);
    } else if(buttonClicked(&TITLE_QUIT_BUTTON, e)){
        game->running = 0;
    }
}

void titleRender(Game *game){
    drawTextBox(&game->ui, TITLE_BOX, "Merlin's Brew", game->ui.titleFont);
    drawButton(&game->ui, &PLAY_BUTTON);
    drawButton(&game->ui, &TITLE_LEADERBOARD_BUTTON);
    drawButton(&game->ui, &TITLE_QUIT_BUTTON);
}

// ---------- Gameplay state ----------

//Resets everything, so every game starts fresh
void gameplayEnter(Game *game){
    GameState *state = &game->state;
    state->level = 1;
    state->health = MAX_HEALTH;
    state->recipesCompleted = 0;
    state->numOnScreen = 0;
    state->timeToSpawn = SPAWN_TIME;
    state->current_recipe_size = START_RECIPE_SIZE;
    newRecipe(state, game->ingredients);
    game->submitStatus = REQUEST_NONE; //Each game can be submitted once
    game->submitId = 0;
    game->cauldron.boxLocation.x = SCREEN_WIDTH/2 - game->cauldron.boxLocation.w/2;
}

void gameplayUpdate(Game *game){
    GameState *state = &game->state;

    state->timeToSpawn -= state->delta_time;
    if(state->timeToSpawn <= 0.0f){
        //The array is far bigger than needed, but never write past its end
        if(state->numOnScreen < MAX_INGREDIENTS){
            state->ingredientsOnScreen[state->numOnScreen] = spawnRandItem(game->ingredients);
            state->numOnScreen++;
        }
        state->timeToSpawn = spawnTime(state);
    }

    const Uint8* currentKeyStates = SDL_GetKeyboardState(NULL);
    if(currentKeyStates[SDL_SCANCODE_LEFT]){
        moveCauldron(&game->cauldron, -1, state->delta_time);
    } else if(currentKeyStates[SDL_SCANCODE_RIGHT]){
        moveCauldron(&game->cauldron, 1, state->delta_time);
    }

    //Stop as soon as the player is out of health
    for(int i = 0; i < state->numOnScreen && state->health > 0; i++){
        Ingredient *item = &state->ingredientsOnScreen[i];
        itemFalling(item, state->delta_time);
        if(item->boxLocation.y > SCREEN_HEIGHT){
            item->visible = 1;
        } else if(touchesCauldron(item->boxLocation, game->cauldron.boxLocation)){
            item->visible = 1;
            checkCol(game, i);
        }
    }
    shrinkArray(state);
}

void gameplayRender(Game *game){
    GameState *state = &game->state;

    SDL_RenderCopy(renderer, game->cauldron.sprite, NULL, &game->cauldron.boxLocation);
    for(int i = 0; i < state->numOnScreen; i++){
        drawFallingItem(&state->ingredientsOnScreen[i]);
    }

    //Draw UI
    SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0);
    SDL_Rect separator = {CUT_OFF, 0, 5, SCREEN_HEIGHT};
    SDL_RenderFillRect(renderer, &separator);
    drawHealth(&game->ui, state->health);
    drawRecipe(&game->ui, state);
    char count[32];
    snprintf(count, sizeof(count), "Recipes: %d", state->recipesCompleted);
    drawTextBox(&game->ui, (SDL_Rect){4, 668, CUT_OFF - 8, 40}, count, game->ui.smallFont);
}

// ---------- Retry state ----------

static const SDL_Rect SCORE_BOX = {290, 36, 700, 128};
static const SDL_Rect NAME_BOX = {290, 182, 440, 80};
static const Button SUBMIT_BUTTON = {{750, 182, 240, 80}, "Submit"};
static const SDL_Rect SUBMIT_RESULT_BOX = {290, 182, 700, 80};
static const SDL_Rect SUBMIT_ERROR_BOX = {420, 270, 440, 36};
static const Button RETRY_BUTTON = {{460, 322, 360, 96}, "Retry"};
static const Button RETRY_LEADERBOARD_BUTTON = {{460, 438, 360, 96}, "Leaderboard"};
static const Button RETRY_QUIT_BUTTON = {{460, 554, 360, 96}, "Quit"};

//The server doesn't accept a score of 0, and each game can only be submitted once
int canSubmit(Game *game){
    return game->state.recipesCompleted > 0 &&
           (game->submitStatus == REQUEST_NONE || game->submitStatus == REQUEST_FAILED);
}

void submitScore(Game *game){
    if(!canSubmit(game) || game->playerName[0] == '\0'){
        return;
    }
    game->submitId = leaderboardSubmit(game->playerName, game->state.recipesCompleted);
    game->submitStatus = game->submitId ? REQUEST_WAITING : REQUEST_FAILED;
}

//Adds typed text to the name, skipping anything the server doesn't accept
void typeName(Game *game, const char *text){
    size_t length = strlen(game->playerName);
    for(; *text != '\0' && length < MAX_NAME; text++){
        char c = *text;
        int allowed = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
                      (c == ' ' && length > 0);
        if(allowed){
            game->playerName[length++] = c;
            game->playerName[length] = '\0';
        }
    }
}

void retryEnter(Game *game){
    (void)game;
    SDL_StartTextInput();
}

void retryExit(Game *game){
    (void)game;
    SDL_StopTextInput();
}

void retryEvent(Game *game, SDL_Event *e){
    if(buttonClicked(&RETRY_BUTTON, e)){
        changeState(game, STATE_GAMEPLAY);
    } else if(buttonClicked(&RETRY_LEADERBOARD_BUTTON, e)){
        openLeaderboard(game);
    } else if(buttonClicked(&RETRY_QUIT_BUTTON, e)){
        game->running = 0;
    } else if(canSubmit(game)){
        if(buttonClicked(&SUBMIT_BUTTON, e)){
            submitScore(game);
        } else if(e->type == SDL_TEXTINPUT){
            typeName(game, e->text.text);
        } else if(e->type == SDL_KEYDOWN){
            SDL_Keycode key = e->key.keysym.sym;
            size_t length = strlen(game->playerName);
            if(key == SDLK_BACKSPACE && length > 0){
                game->playerName[length - 1] = '\0';
            } else if((key == SDLK_RETURN || key == SDLK_KP_ENTER) && !e->key.repeat){
                submitScore(game);
            }
        }
    }
}

//1st, 2nd, 3rd, 4th... but 11th, 12th and 13th
const char *rankSuffix(int rank){
    if(rank % 100 >= 11 && rank % 100 <= 13){
        return "th";
    }
    switch(rank % 10){
        case 1: return "st";
        case 2: return "nd";
        case 3: return "rd";
        default: return "th";
    }
}

void retryRender(Game *game){
    UIAssets *ui = &game->ui;
    char text[64];
    snprintf(text, sizeof(text), "Recipes completed: %d", game->state.recipesCompleted);
    drawTextBox(ui, SCORE_BOX, text, ui->buttonFont);

    if(canSubmit(game)){
        //The | shows where you are typing
        snprintf(text, sizeof(text), "%s |", game->playerName);
        drawTextBox(ui, NAME_BOX, game->playerName[0] ? text : "Type your name", ui->buttonFont);
        drawButton(ui, &SUBMIT_BUTTON);
        if(game->submitStatus == REQUEST_FAILED){
            drawTextBox(ui, SUBMIT_ERROR_BOX, "Could not save, please try again", ui->smallFont);
        }
    } else if(game->submitStatus == REQUEST_WAITING){
        drawTextBox(ui, SUBMIT_RESULT_BOX, "Saving...", ui->buttonFont);
    } else if(game->submitStatus == REQUEST_DONE){
        snprintf(text, sizeof(text), "You placed %d%s!", game->submitRank, rankSuffix(game->submitRank));
        drawTextBox(ui, SUBMIT_RESULT_BOX, text, ui->buttonFont);
    }

    drawButton(ui, &RETRY_BUTTON);
    drawButton(ui, &RETRY_LEADERBOARD_BUTTON);
    drawButton(ui, &RETRY_QUIT_BUTTON);
}

// ---------- Leaderboard state ----------

static const SDL_Rect LEADERBOARD_TITLE_BOX = {390, 20, 500, 96};
static const SDL_Rect LEADERBOARD_PANEL = {290, 132, 700, 464};
static const SDL_Rect LEADERBOARD_MESSAGE_BOX = {340, 310, 600, 96};
static const Button BACK_BUTTON = {{460, 612, 360, 96}, "Back"};

void fetchLeaderboard(Game *game){
    game->fetchId = leaderboardFetch();
    game->fetchStatus = game->fetchId ? REQUEST_WAITING : REQUEST_FAILED;
}

void leaderboardEnter(Game *game){
    fetchLeaderboard(game);
}

void leaderboardHandleEvent(Game *game, SDL_Event *e){
    if(buttonClicked(&BACK_BUTTON, e) || (e->type == SDL_KEYDOWN && e->key.keysym.sym == SDLK_ESCAPE)){
        changeState(game, game->leaderboardFrom);
    }
}

void leaderboardRender(Game *game){
    UIAssets *ui = &game->ui;
    drawTextBox(ui, LEADERBOARD_TITLE_BOX, "Leaderboard", ui->buttonFont);
    drawButton(ui, &BACK_BUTTON);

    const char *message = NULL;
    if(game->fetchStatus == REQUEST_FAILED){
        message = "Leaderboard offline";
    } else if(game->fetchStatus != REQUEST_DONE){
        message = "Loading...";
    } else if(game->leaderboard.rowCount == 0){
        message = "No scores yet";
    }
    if(message != NULL){
        drawTextBox(ui, LEADERBOARD_MESSAGE_BOX, message, ui->buttonFont);
        return;
    }

    drawBox(ui, LEADERBOARD_PANEL, 6);
    int rowHeight = 42;
    int firstLine = LEADERBOARD_PANEL.y + 54;
    for(int i = 0; i < game->leaderboard.rowCount; i++){
        LeaderboardRow *row = &game->leaderboard.rows[i];
        int y = firstLine + i * rowHeight;
        char number[16];
        snprintf(number, sizeof(number), "%d", row->rank);
        drawTextLine(number, ui->rowFont, LEADERBOARD_PANEL.x + 100, y, 60, ALIGN_RIGHT);
        drawTextLine(row->name, ui->rowFont, LEADERBOARD_PANEL.x + 150, y, 360, ALIGN_LEFT);
        snprintf(number, sizeof(number), "%d", row->score);
        drawTextLine(number, ui->rowFont, LEADERBOARD_PANEL.x + LEADERBOARD_PANEL.w - 70, y, 100, ALIGN_RIGHT);
    }
}

//Runs when a reply arrives from the server. The main loop calls this whatever state we are in, so a
//reply isn't lost if the player changes screens while waiting. Old replies have an old id and are ignored.
void handleLeaderboardResult(Game *game, const LeaderboardResult *result){
    if(result->requestId == game->submitId){
        game->submitStatus = result->ok ? REQUEST_DONE : REQUEST_FAILED;
        game->submitRank = result->rank;
        if(result->ok && game->currentState == STATE_LEADERBOARD){
            fetchLeaderboard(game); //Show the new score
        }
    } else if(result->requestId == game->fetchId){
        game->fetchStatus = result->ok ? REQUEST_DONE : REQUEST_FAILED;
        game->leaderboard = *result;
    }
}

//To add a state: add it to StateId, write the functions it needs, then add a row here.
//Switch to it from anywhere with changeState(game, STATE_YOURS).
static const StateHandlers STATES[STATE_COUNT] = {
    //                     enter             handleEvent             update          render             exit
    [STATE_TITLE]       = {NULL,             titleEvent,             NULL,           titleRender,       NULL},
    [STATE_GAMEPLAY]    = {gameplayEnter,    NULL,                   gameplayUpdate, gameplayRender,    NULL},
    [STATE_RETRY]       = {retryEnter,       retryEvent,             NULL,           retryRender,       retryExit},
    [STATE_LEADERBOARD] = {leaderboardEnter, leaderboardHandleEvent, NULL,           leaderboardRender, NULL},
};

int main(int argc, char* argv[]){  
    (void)argc;
    (void)argv;
    srand(time(NULL));
    static Game game;
    if(init() != 0){
        sdl_close();
        return -1;
    }
    if(loadAssets(&game.cauldron, game.ingredients, &game.ui) == -1){
        freeAssets(&game);
        sdl_close();
        return -1;
    }
    //The game still works without the leaderboard, so carry on if this fails
    char serverFile[1024];
    assetPath(serverFile, sizeof(serverFile), "server.txt");
    if(leaderboardInit(serverFile) != 0){
        fprintf(stderr, "Leaderboard could not be initialized\n");
    }
    SDL_StopTextInput(); //SDL starts with this on, only the retry screen needs it
    game.running = 1;
    game.currentState = STATE_TITLE;
    Uint64 last_time = SDL_GetPerformanceCounter();

    //Main loop. It only runs the current state, the game itself lives in the state functions.
    while(game.running){
        const StateHandlers *current = &STATES[game.currentState];

        SDL_Event e;
        while(SDL_PollEvent(&e) != 0){
            if(e.type == SDL_QUIT){
                game.running = 0;
            } else if(leaderboardEvent() != 0 && e.type == leaderboardEvent()){
                handleLeaderboardResult(&game, e.user.data1);
                free(e.user.data1);
            } else if(current->handleEvent){
                current->handleEvent(&game, &e);
            }
        }

        //Calculate delta time, track time between frames
        Uint64 current_time = SDL_GetPerformanceCounter();
        game.state.delta_time = (float)(current_time - last_time) / (float)SDL_GetPerformanceFrequency();
        if(game.state.delta_time > 0.05f){
            game.state.delta_time = 0.05f;
        }
        last_time = current_time;

        if(current->update){
            current->update(&game);
        }

        //Sets background color
        SDL_SetRenderDrawColor(renderer, 0xF5, 0xD2, 0xBE, 1);
        SDL_RenderClear(renderer);
        if(current->render){
            current->render(&game);
        }
        //Renders everything in the present renderer
        SDL_RenderPresent(renderer);

        if(game.stateChanged){
            game.stateChanged = 0;
            if(current->exit){
                current->exit(&game);
            }
            game.currentState = game.nextState;
            if(STATES[game.currentState].enter){
                STATES[game.currentState].enter(&game);
            }
        }
        SDL_Delay(16);
    }
    SDL_HideWindow(window); //Cancelling a request can take a moment, so close the window first
    leaderboardClose();
    freeAssets(&game);
    sdl_close();
    return 0;
}
