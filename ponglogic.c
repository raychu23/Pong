#include "ponglogic.h"
#include <math.h>
#include <stdbool.h>

#define PI 3.1415926
#define REFLECTANG 170.0
#define EPSILON 0.000001

typedef struct gameinfowithdist {
    gameinfo_t info;
    double distance;
} gameinfowithdist_t;

// calculate reflect angle
static double paddlereflect (double curang, double hitperc, double limrange, bool reflectleft) {
    curang = 180.0 - curang;
    double bonus = reflectleft ? (hitperc - 0.5) * 2.0 * 60.0 : - (hitperc - 0.5) * 2.0 * 60.0; // additional angle
    double unfixedang = curang + bonus;
    if (unfixedang >= 360) {
        unfixedang -= 360;
    }
    if (unfixedang < 0) {
        unfixedang += 360.0;
    } // to ensure angle is in 360 degrees bound
    double fixedang = unfixedang;
    // detect reflect limitation based on where ball hits paddle, and which paddle ball hits
    if (reflectleft) {
        if ((unfixedang > (limrange / 2)) && (unfixedang < (360 - (limrange / 2)))) {
            if (unfixedang < 180) {
                fixedang = limrange / 2;
            } else {
                fixedang = 360 - (limrange / 2);
            }
        }
    } else {
        if ((unfixedang < (180 - (limrange / 2))) || (unfixedang > (180 + (limrange / 2)))) {
            if (unfixedang < 180) {
                fixedang = (180 - (limrange / 2));
            } else {
                fixedang = (180 + (limrange / 2));
            }
        }
    }  // limit reflect angle to be in limrange bound
    return fixedang;
}

// get the idea from swept aabb
// https://gamedev.net/tutorials/programming/general-and-gameplay-programming/swept-aabb-collision-detection-and-response-r3084
// not a good idea, implementation is suffering
// revision: nope, it was a piece of cake comparing to network issues
static gameinfo_t simkernel (gameinfo_t gameinfo, double remainingdist) {
    bool distflag = true;

    while (distflag) {
        double theta = gameinfo.ball_ang * (PI / 180.0);

        // detect distance until hit paddle1
        double reach_x_dist_rightp1 = ((gameinfo.paddle_1_x + gameinfo.paddle_width / 2.0 + gameinfo.ball_radius) - gameinfo.ball_x) / cos(theta);
        double reach_x_dist_leftp1 = ((gameinfo.paddle_1_x - gameinfo.paddle_width / 2.0 - gameinfo.ball_radius) - gameinfo.ball_x) / cos(theta);
        double enter_xp1 = fmin(reach_x_dist_leftp1, reach_x_dist_rightp1);
        double exit_xp1 = fmax(reach_x_dist_leftp1, reach_x_dist_rightp1);

        double enter_yp1;
        double exit_yp1;
        // avoid situation that ball is flying horizontally, which causes sin to be 0
        if (fabs(sin(theta)) < 1e-10) {
            double halfy = gameinfo.paddle_height / 2.0 + gameinfo.ball_radius;
            if (fabs(gameinfo.ball_y - gameinfo.paddle_1_y) <= halfy) { // will hit paddle
                enter_yp1 = -INFINITY;
                exit_yp1 = INFINITY; // setting y range to infinite, so reflect decission is purly based on x
            } else { // won't hit paddle
                enter_yp1 = INFINITY;
                exit_yp1 = -INFINITY; // creating impossible range that will always be choosen and ignored, since ball won't collide with paddle
            }
        } else {
            double reach_y_dist_rightp1 = ((gameinfo.paddle_1_y + gameinfo.paddle_height / 2.0 + gameinfo.ball_radius) - gameinfo.ball_y) / sin(theta);
            double reach_y_dist_leftp1 = ((gameinfo.paddle_1_y - gameinfo.paddle_height / 2.0 - gameinfo.ball_radius) - gameinfo.ball_y) / sin(theta);
            enter_yp1 = fmin(reach_y_dist_leftp1, reach_y_dist_rightp1);
            exit_yp1 = fmax(reach_y_dist_leftp1, reach_y_dist_rightp1);
        }

        double enterdistp1 = fmax(enter_xp1, enter_yp1);
        double exitdistp1 = fmin(exit_xp1, exit_yp1);

        if (enterdistp1 < 0 || exitdistp1 < enterdistp1) {
            enterdistp1 = INFINITY;
        }

        // detect distance until hit paddle2
        double reach_x_dist_rightp2 = ((gameinfo.paddle_2_x + gameinfo.paddle_width / 2.0 + gameinfo.ball_radius) - gameinfo.ball_x) / cos(theta);
        double reach_x_dist_leftp2 = ((gameinfo.paddle_2_x - gameinfo.paddle_width / 2.0 - gameinfo.ball_radius) - gameinfo.ball_x) / cos(theta);
        double enter_xp2 = fmin(reach_x_dist_leftp2, reach_x_dist_rightp2);
        double exit_xp2 = fmax(reach_x_dist_leftp2, reach_x_dist_rightp2);

        double enter_yp2;
        double exit_yp2;
        // avoid situation that ball is flying horizontally, which causes sin to be 0
        if (fabs(sin(theta)) < 1e-10) {
            double halfy = gameinfo.paddle_height / 2.0 + gameinfo.ball_radius;
            if (fabs(gameinfo.ball_y - gameinfo.paddle_2_y) <= halfy) { // will hit paddle
                enter_yp2 = -INFINITY;
                exit_yp2 = INFINITY; // setting y range to infinite, so reflect decission is purly based on x
            } else { // won't hit paddle
                enter_yp2 = INFINITY;
                exit_yp2 = -INFINITY; // creating impossible range that will always be choosen and ignored, since ball won't collide with paddle
            }
        } else {
            double reach_y_dist_rightp2 = ((gameinfo.paddle_2_y + gameinfo.paddle_height / 2.0 + gameinfo.ball_radius) - gameinfo.ball_y) / sin(theta);
            double reach_y_dist_leftp2 = ((gameinfo.paddle_2_y - gameinfo.paddle_height / 2.0 - gameinfo.ball_radius) - gameinfo.ball_y) / sin(theta);
            enter_yp2 = fmin(reach_y_dist_leftp2, reach_y_dist_rightp2);
            exit_yp2 = fmax(reach_y_dist_leftp2, reach_y_dist_rightp2);
        }
        double enterdistp2 = fmax(enter_xp2, enter_yp2);
        double exitdistp2 = fmin(exit_xp2, exit_yp2);

        if (enterdistp2 < 0 || exitdistp2 < enterdistp2) {
            enterdistp2 = INFINITY;
        }
        
        // detect distance until hit up edge
        double reach_y_dist_top;
        // avoid situation that ball is flying horizontally, which causes sin to be 0
        if (fabs(sin(theta)) < 1e-10) {
            reach_y_dist_top = INFINITY;
        } else {
            reach_y_dist_top = (gameinfo.window_height - gameinfo.ball_radius - gameinfo.ball_y) / sin(theta);
        }

        // detevt distance until hit down edge
        double reach_y_dist_btm;
        // avoid situation that ball is flying horizontally, which causes sin to be 0
        if (fabs(sin(theta)) < 1e-10) {
            reach_y_dist_btm = INFINITY;
        } else {
            reach_y_dist_btm = (0 + gameinfo.ball_radius - gameinfo.ball_y) / sin(theta);
        }

        if (reach_y_dist_top < 0 || sin(theta) <= 0) {
            reach_y_dist_top = INFINITY;
        }

        if (reach_y_dist_btm < 0 || sin(theta) >= 0) {
            reach_y_dist_btm = INFINITY;
        }

        double mindist = fmin(fmin(enterdistp1, enterdistp2), fmin(reach_y_dist_top, reach_y_dist_btm));
        double movex;
        double movey;

        if(mindist > remainingdist) { // does not hit anything
            distflag = false;
            movex = cos(theta) * remainingdist;
            movey = sin(theta) * remainingdist;
            gameinfo.ball_x = gameinfo.ball_x + movex;
            gameinfo.ball_y = gameinfo.ball_y + movey; // move ball
        } else { // hit something, handle new ball position and angle, then start next round using remaining distance
            movex = cos(theta) * mindist;
            movey = sin(theta) * mindist;
            remainingdist = remainingdist - mindist;
            double padttlltlength = (gameinfo.paddle_height + (gameinfo.ball_radius * 2.0));
            double newang;
            if (mindist == enterdistp1) { // hit paddle 1
                gameinfo.ball_x = gameinfo.ball_x + movex;
                gameinfo.ball_y = gameinfo.ball_y + movey; // move ball
                newang = paddlereflect (gameinfo.ball_ang, (gameinfo.ball_y - (gameinfo.paddle_1_y - padttlltlength / 2)) / padttlltlength, REFLECTANG, true);
                gameinfo.ball_x = gameinfo.paddle_1_x + gameinfo.paddle_width / 2.0 + gameinfo.ball_radius + EPSILON; // if not hitting front of board, teleport the ball to the front
            } else if (mindist == enterdistp2) { // hit paddle 2
                gameinfo.ball_x = gameinfo.ball_x + movex;
                gameinfo.ball_y = gameinfo.ball_y + movey; // move ball
                newang = paddlereflect (gameinfo.ball_ang, (gameinfo.ball_y - (gameinfo.paddle_2_y - padttlltlength / 2)) / padttlltlength, REFLECTANG, false);
                gameinfo.ball_x = gameinfo.paddle_2_x - gameinfo.paddle_width / 2.0 - gameinfo.ball_radius - EPSILON; // if not hitting front of board, teleport the ball to the front
            } else { // hit top/bottom
                double tinymove;
                if (mindist == reach_y_dist_top) {
                    tinymove = - EPSILON;
                } else {
                    tinymove = EPSILON;
                }
                newang = 360.0 - gameinfo.ball_ang; // reflect, and move in by elsilon
                newang = newang + 360;
                while (newang >= 360) {
                    newang -= 360;
                }
                gameinfo.ball_x = gameinfo.ball_x + movex;
                gameinfo.ball_y = gameinfo.ball_y + movey + tinymove;
            }
            gameinfo.ball_ang = newang;
        }
        
    }
    return gameinfo;
}

// move paddle by given frame, while ensuring it stay in bound
void move_paddle (gameinfo_t * gameinfoptr, int moveframe, int playerid) {
    if (moveframe <= 0) {
        return;
    }
    for(int i = 0; i < moveframe; i++) {
        if (playerid == 1) {
        if (gameinfoptr->paddle_1_movedir == 1) {
            gameinfoptr->paddle_1_y += gameinfoptr->paddle_spd;
            if (gameinfoptr->paddle_1_y + (gameinfoptr->paddle_height / 2) > gameinfoptr->window_height) {
                gameinfoptr->paddle_1_y = gameinfoptr->window_height - (gameinfoptr->paddle_height / 2);
            }
        }
        if (gameinfoptr->paddle_1_movedir == -1) {
            gameinfoptr->paddle_1_y -= gameinfoptr->paddle_spd;
            if (gameinfoptr->paddle_1_y - (gameinfoptr->paddle_height / 2) < 0) {
                gameinfoptr->paddle_1_y = gameinfoptr->paddle_height / 2;
            }
        }
    } else {
        if (gameinfoptr->paddle_2_movedir == 1) {
            gameinfoptr->paddle_2_y += gameinfoptr->paddle_spd;
            if (gameinfoptr->paddle_2_y + (gameinfoptr->paddle_height / 2) > gameinfoptr->window_height) {
                gameinfoptr->paddle_2_y = gameinfoptr->window_height - (gameinfoptr->paddle_height / 2);
            }
        }
        if (gameinfoptr->paddle_2_movedir == -1) {
            gameinfoptr->paddle_2_y -= gameinfoptr->paddle_spd;
            if (gameinfoptr->paddle_2_y - (gameinfoptr->paddle_height / 2) < 0) {
                gameinfoptr->paddle_2_y = gameinfoptr->paddle_height / 2;
            }
        }
    }
    }
}

// simulate the play in next simframe frames
int simulator (gameinfo_t * gameinfoptr, int simframe) {
    double distance = gameinfoptr->ball_spd;
    for(int i = 0; i < simframe; i++) {
        move_paddle(gameinfoptr, 1, 1);
        move_paddle(gameinfoptr, 1, 2);
        gameinfo_t newgameinfo = * gameinfoptr;
        if (gameinfoptr->ismoving) {
            newgameinfo = simkernel(* gameinfoptr, distance);
        }
        * gameinfoptr = newgameinfo;
        gameinfoptr->tickcount += 1;
    }
    return 0;
}