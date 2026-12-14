#include "pongrender.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdio.h>
#include <stdbool.h>

#define TEXTLENGTH 100

// most of implementation ideas come from https://tjumyk.github.io/sdl-tutorial-cn/contents.html
// and impelementation details come from https://wiki.libsdl.org/SDL2/index
// this part took more time than we expected

// basically this file work as a class, so use global as some kind of internal variable that presist among multiple functions call
static SDL_Window *window = NULL;
static SDL_Renderer *renderer = NULL;

static TTF_Font *ui_font = NULL;
static TTF_Font *ui_title_font = NULL;

// those procedures work as local procedures, so they are static
// I miss java

// initialize fonts
static int ui_init(void) {
    if (TTF_Init() == -1) {
        return -1;
    }

    ui_font = TTF_OpenFont("pongfont.ttf", 24);
    ui_title_font = TTF_OpenFont("pongfont.ttf", 56);

    // error handler
    if (!ui_font || !ui_title_font) {
        if (ui_font) {
             TTF_CloseFont(ui_font);
        }
        if (ui_title_font) {
            TTF_CloseFont(ui_title_font);
        }

        ui_font = NULL;
        ui_title_font = NULL;

        TTF_Quit();
        return -1;
    }

    return 0;
}

// release font resources
static void ui_close(void) {
    if (ui_font) {
        TTF_CloseFont(ui_font);
    }
    if (ui_title_font) {
        TTF_CloseFont(ui_title_font);
    } 

    ui_font = NULL;
    ui_title_font = NULL;

    TTF_Quit();
}

// clear screen
static void ui_clear(void) {
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255); // just use black to print whole screen
    SDL_RenderClear(renderer);
}

// draw text centered at (x, y)
static void ui_text(const char *text, TTF_Font *font, int x, int y, SDL_Color color) {
    // check if font is valid
    if (!font) {
        return;
    }

    // and surface
    SDL_Surface *surface = TTF_RenderUTF8_Blended(font, text, color);

    if (!surface) {
        return;
    }

    // and texture
    SDL_Texture *texture = SDL_CreateTextureFromSurface(renderer, surface);

    if (texture) { // actually print the text
        SDL_Rect rect = {x - (surface->w / 2), y - (surface->h / 2), surface->w, surface->h};

        SDL_RenderCopy(renderer, texture, NULL, &rect);
        // now free texture
        SDL_DestroyTexture(texture);
    }
    // and surface
    SDL_FreeSurface(surface);
}

// check if a point is inside a button
static bool ui_inside(SDL_Rect rect, int x, int y) {
    return (x >= rect.x) && (x < rect.x + rect.w) && (y >= rect.y) && (y < rect.y + rect.h);
}

// create a button centered at (x, y)
static SDL_Rect ui_rect(int x, int y, int width, int height) {
    SDL_Rect rect = {x - (width / 2), y - (height / 2), width, height};
    return rect;
}

// draw a button with hover effect
static void ui_button(SDL_Rect rect, const char *text) {
    int mouse_x, mouse_y;
    SDL_GetMouseState(&mouse_x, &mouse_y);

    // button text color
    SDL_Color nothovercol = {255, 255, 255, 255};
    SDL_Color hovercol = {0, 0, 0, 255};

    // detect if mouse is on the ui or not, if so, trigger hover effect
    bool hover = ui_inside(rect, mouse_x, mouse_y);

    SDL_Color textcolor = hover ? hovercol : nothovercol;

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

    if (hover) { // hovered, filled rectangle
        SDL_RenderFillRect(renderer, &rect);
    } else { // not hovered, empty rectangle
        SDL_RenderDrawRect(renderer, &rect);
    }

    // draw text
    ui_text(text, ui_font, rect.x + (rect.w / 2), rect.y + (rect.h / 2), textcolor);
}

// check for button click
static bool ui_clicked(SDL_Event event, SDL_Rect rect) {
    return (event.type == SDL_MOUSEBUTTONDOWN) && (event.button.button == SDL_BUTTON_LEFT) && (ui_inside(rect, event.button.x, event.button.y));
}









// initialize display
int display_init(renderinfo_t renderinfo) {
    int width = renderinfo.window_width;
    int height = renderinfo.window_height;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return -1;
    }

    window = SDL_CreateWindow(
        "Pong",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        width, height,
        SDL_WINDOW_SHOWN
    );

    if (!window) {
        fprintf(stderr, "create window error: %s\n", SDL_GetError());
        display_close();
        return -1;
    }

    renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED
    );

    if (!renderer) {
        fprintf(stderr, "render error: %s\n", SDL_GetError());
        display_close();
        return -1;
    }

    if (ui_init() == -1) {
        fprintf(stderr, "ui initialization error: %s\n", TTF_GetError());

        display_close();
        return -1;
    }

    return 0;
}





// main menu, only render one frame
rend_action_t display_main(int score) {
    if (!renderer) {
        return QUIT;
    }

    int width; 
    int height;
    SDL_GetRendererOutputSize(renderer, &width, &height);

    SDL_Color white = {255, 255, 255, 255};

    // initialize buttons
    SDL_Rect play_button = ui_rect(width / 2, height * 7/10, 200, 45);
    SDL_Rect quit_button = ui_rect(width / 2, height * 8/10, 200, 45);

    rend_action_t action = NONE;
    SDL_Event event;

    // handle different situation
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return QUIT;
        }

        if (ui_clicked(event, play_button)) {
            action = PLAY;
        }

        if (ui_clicked(event, quit_button)) {
            return QUIT;
        }
    }

    // convert rating into a string
    char rating[TEXTLENGTH];
    snprintf(rating, sizeof(rating), "Rating: %d", score);

    // clear previous stuff
    ui_clear();

    // render texts and buttons
    ui_text("PONG", ui_title_font, width / 2, height / 5, white);
    ui_text(rating, ui_font, width / 2, height * 2 / 5, white);

    ui_button(play_button, "PLAY");
    ui_button(quit_button, "QUIT");

    SDL_RenderPresent(renderer);

    // return action
    return action;
}






// matching 
rend_action_t display_matching(double waiting_time) {
    if (!renderer) {
        return QUIT;
    }

    int width;
    int height;
    SDL_GetRendererOutputSize(renderer, &width, &height);

    SDL_Color white = {255, 255, 255, 255};

    // initialize button
    SDL_Rect cancel_button = ui_rect(width / 2, height * 4/5, 200, 45);

    rend_action_t action = NONE;
    SDL_Event event;

    // handle quit and return
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return QUIT;
        }

        if (ui_clicked(event, cancel_button)) {
            action = CANCEL;
        }
    }

    // render timer and other texts
    char timer[TEXTLENGTH];

    snprintf(timer, sizeof(timer), "Waiting: %.1f s", waiting_time);

    // clear previous screen
    ui_clear();

    // render texts and button
    ui_text("MATCHING...", ui_title_font, width / 2, height * 1/5, white);
    ui_text("Searching for an opponent", ui_font, width / 2, height * 3/5, white);
    ui_text(timer, ui_font, width / 2, height * 2/5, white);

    ui_button(cancel_button, "CANCEL");

    SDL_RenderPresent(renderer);

    return action;
}






// reder results
rend_action_t display_result(bool win, int score_1, int score_2, int old_rating, int new_rating) {
    if (!renderer) {
        return QUIT;
    }

    int width;
    int height;
    SDL_GetRendererOutputSize(renderer, &width, &height);

    SDL_Color white = {255, 255, 255, 255};
    SDL_Color green = {100, 220, 140, 255};
    SDL_Color red = {240, 100, 100, 255};

    // initialize buttons
    SDL_Rect play_button = ui_rect(width / 2, height * 7 / 10, 250, 45);
    SDL_Rect menu_button = ui_rect(width / 2, height * 8 / 10, 250, 45);

    rend_action_t action = NONE;
    SDL_Event event;

    // handle events
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return QUIT;
        }

        if (ui_clicked(event, play_button)) {
            action = PLAY;
        }

        if (ui_clicked(event, menu_button)) {
            action = MENU;
        }
    }

    char score_text[TEXTLENGTH];
    char rating_text[TEXTLENGTH];
    char change_text[TEXTLENGTH];

    int change = new_rating - old_rating;

    // adjust printed texts
    snprintf(score_text, sizeof(score_text), "%d : %d", score_1, score_2);
    snprintf(rating_text, sizeof(rating_text), "Rating: %d -> %d", old_rating, new_rating);

    if (change >= 0) {
        snprintf(change_text, sizeof(change_text), "+%d", change);
    } else {
        snprintf(change_text, sizeof(change_text), "%d", change);
    }
    
    // clear previous content
    ui_clear();

    // then print new contents
    ui_text(win ? "VICTORY" : "DEFEAT", ui_title_font,  width / 2, height * 2 / 10, white);
    ui_text(score_text, ui_title_font, width / 2, height * 4 / 10, white);
    ui_text(rating_text, ui_font, width / 2, height * 5 / 10, white);
    ui_text(change_text, ui_font, width / 2, height * 6 / 10, change > 0 ? green : (change < 0 ? red : white));

    ui_button(play_button, "PLAY AGAIN");
    ui_button(menu_button, "MAIN MENU");

    SDL_RenderPresent(renderer);

    return action;
}





// update game
rend_action_t display_update(renderinfo_t renderinfo, int countdown) {
    if (!renderer) {
        return QUIT;
    }

    // clear screen
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    SDL_RenderClear(renderer);

    // set drawing color to white
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

    rend_action_t action = NONE;
    SDL_Event event;

    // handle events
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return QUIT;
        }
    }

    // paddle 1
    SDL_Rect paddle1 = {
        renderinfo.paddle_1_x - renderinfo.paddle_width / 2,
        renderinfo.paddle_1_y - renderinfo.paddle_height / 2, // locate top left corner
        renderinfo.paddle_width,
        renderinfo.paddle_height
    };

    // paddle 2
    SDL_Rect paddle2 = {
        renderinfo.paddle_2_x - renderinfo.paddle_width / 2,
        renderinfo.paddle_2_y - renderinfo.paddle_height / 2, // locate top left corner
        renderinfo.paddle_width,
        renderinfo.paddle_height
    };

    // and the ball
    SDL_Rect ball = {
        renderinfo.ball_x - renderinfo.ball_radius,
        renderinfo.ball_y - renderinfo.ball_radius,
        renderinfo.ball_radius * 2.0,
        renderinfo.ball_radius * 2.0
    };

    // draw objects onto paintboard
    SDL_RenderFillRect(renderer, &paddle1);
    SDL_RenderFillRect(renderer, &paddle2);
    SDL_RenderFillRect(renderer, &ball);


    // and score, latency
    SDL_Color white = {255, 255, 255, 255};

    char score_text[TEXTLENGTH];
    char ping_text[TEXTLENGTH];

    snprintf(score_text, sizeof(score_text), "%d : %d", renderinfo.p1point, renderinfo.p2point);
    snprintf(ping_text, sizeof(ping_text), "Ping: %d ms", renderinfo.delayms);

    ui_text(score_text, ui_title_font, renderinfo.window_width / 2, 40, white);
    ui_text(ping_text, ui_font, renderinfo.window_width - 100, 25, white);

    if (countdown != 0) {
        // set drawing color to white with alpha
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 150);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_Rect cover =  {
            0,
            0,
            renderinfo.window_width,
            renderinfo.window_height
        };
        // paint the background and count down number
        SDL_RenderFillRect(renderer, &cover);
        char countdownstr[TEXTLENGTH];
        snprintf(countdownstr, sizeof(countdownstr), "%d", countdown);
        ui_text(countdownstr, ui_title_font, renderinfo.window_width / 2, renderinfo.window_height / 2, white);
    }


    SDL_RenderPresent(renderer);

    return action;
}

// detect if window is still opening or not
// not using now, replaced by returning rend_action
int display_opening(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            return 0;
        }
    }
    return 1;
}

// release all resources and close display window
void display_close(void) {
    if (renderer) {
        SDL_DestroyRenderer(renderer);
        renderer = NULL;
    }
    if (window) {
        SDL_DestroyWindow(window);
        window = NULL;
    }
    ui_close();
    SDL_Quit();
}

// -1: down, 1: up, 0: no move
int getkeyboardaction(char* upbtn, char* downbtn) {
    SDL_Scancode up = SDL_GetScancodeFromName(upbtn);
    SDL_Scancode down = SDL_GetScancodeFromName(downbtn);

    const Uint8 *updown = SDL_GetKeyboardState(NULL);

    if (updown[up]) {
        if (updown[down]) {
            return 0;
        } else {
            return 1;
        }
    } else if (updown[down]) {
        return -1;
    }

    return 0;
}

// convert gameinfos into renderinfos
renderinfo_t convertrender (double scale, gameinfo_t gameinfo) {
    renderinfo_t renderinfo;
    renderinfo.p1point = gameinfo.p1point;
    renderinfo.p2point = gameinfo.p2point;
    renderinfo.delayms = 0;
    renderinfo.ball_x = (int)(gameinfo.ball_x * scale);
    renderinfo.ball_y = (int)((gameinfo.window_height - gameinfo.ball_y) * scale);
    renderinfo.ball_radius = (int)(scale * gameinfo.ball_radius);
    renderinfo.paddle_1_x = (int)(gameinfo.paddle_1_x * scale);
    renderinfo.paddle_1_y = (int)((gameinfo.window_height - gameinfo.paddle_1_y) * scale);
    renderinfo.paddle_2_x = (int)(gameinfo.paddle_2_x * scale);
    renderinfo.paddle_2_y = (int)((gameinfo.window_height - gameinfo.paddle_2_y) * scale);
    renderinfo.paddle_width = (int) (gameinfo.paddle_width * scale);
    renderinfo.paddle_height = (int) (gameinfo.paddle_height * scale);
    renderinfo.window_width = (int) (gameinfo.window_width * scale);
    renderinfo.window_height = (int) (gameinfo.window_height * scale);
    return renderinfo;
}
