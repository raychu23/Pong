#if !defined(PONGRENDER_H)
#define PONGRENDER_H

#include <stdbool.h>
#include "ponglogic.h"
// render informations
typedef struct renderinfo {
    int p1point;
    int p2point;
    int delayms;
    int ball_x;
    int ball_y;
    int ball_radius;
    int paddle_1_x;
    int paddle_1_y;
    int paddle_2_x;
    int paddle_2_y;
    int paddle_width;
    int paddle_height;
    int window_width;
    int window_height;
} renderinfo_t;

// possible actions list on main page
typedef enum rend_action {
    NONE,
    PLAY,
    CANCEL,
    MENU,
    QUIT
} rend_action_t;

// display main menu and current skill rating
rend_action_t display_main(int score);

// display matchmaking screen
rend_action_t display_matching(double waiting_time);

// display match result and rating changes
rend_action_t display_result(
    bool win,
    int score_1,
    int score_2,
    int old_rating,
    int new_rating
);

// initialize display
int display_init(renderinfo_t renderinfo);

// update game
rend_action_t display_update(renderinfo_t renderinfo, int countdown);

// detect if window is still opening or not
int display_opening(void);

// release all resources and close display window
void display_close(void);

// -1: down, 1: up, 0: no move
int getkeyboardaction(char* upbtn, char* downbtn);

// convert gameinfos into renderinfos
renderinfo_t convertrender (double scale, gameinfo_t gameinfo);

#endif
