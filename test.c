#include "pongrender.h"
#include <SDL2/SDL.h>
#include <stdio.h>

int main(void) {
    if (display_init(800, 600) != 0) {
        fprintf(stderr, "Failed to initialize display\n");
        return 1;
    }

    // Static game state
    int ball_x = 400;
    int ball_y = 300;
    int paddle1_y = 250;
    int paddle2_y = 350;

    display_update(ball_x, ball_y, paddle1_y, paddle2_y);

    // Keep window open until closed
    while (display_opening()) {
        SDL_Delay(16);
    }

    display_close();
    return 0;
}
