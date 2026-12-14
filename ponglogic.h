#if !defined(PONGLOGIC_H)
#define PONGLOGIC_H

#include <stdbool.h>
typedef struct gameinfo {
    int playerid;
    int rating;
    bool cancel;
    bool ismoving;
    
    double serverstarttime;
    bool roundend;
    bool gameend;
    int p1point;
    int p2point;
    int tickcount;
    double ball_x;
    double ball_y;
    double ball_spd;
    double ball_ang;
    double ball_radius; // even though it is called radius, ball is actually a square
    int paddle_1_x;
    int paddle_1_y;
    int paddle_1_movedir;
    int paddle_2_x;
    int paddle_2_y;
    int paddle_2_movedir;
    int paddle_width;
    int paddle_height;
    double paddle_spd;
    int window_width;
    int window_height;
} gameinfo_t;

typedef struct input {
    int paddle_1_spd;
    int paddle_2_spd;
} input_t;

// move paddle by given frame, while ensuring it stay in bound
void move_paddle (gameinfo_t * gameinfoptr, int moveframe, int playerid);

// simulate the play in next simframe frames
int simulator (gameinfo_t * gameinfoptr, int simframe);

#endif