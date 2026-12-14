#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <math.h>
#include "ponglogic.h"
#include "network.h"
#include "socket.h"
#include "pongrender.h"


#define MAX_PLAYERS 100
#define FRAME_MS (1000.0 / 30.0)
#define WIN_SCORE 10
#define COUNTDOWN_MS 3000.0

typedef enum playerstate {IDLE, WAITING, PLAYING} playerstate_t;

bool potato = false;; // why is here a potato?
bool badpotato = false; // and a bad potato?
int lag;
#define MINLAG 400
#define MAXLAG 600
#define INITLAG 500
static pthread_mutex_t potato_mutex = PTHREAD_MUTEX_INITIALIZER; // ?????

typedef struct room {
    gameinfo_t gameinfo;
    pthread_mutex_t mutex;
    double starttime;
    int rating[2];
    int users; // two network threads and one simulator thread per room
    unsigned int seed; // generate some random number needed when initializing/reseting room
    int ticks; // number of frames since room created
    double lastp1sendtime;
    double lastp2sendtime;
} room_t;

typedef struct player {// existing player status
    bool connected;
    int fd;
    int rating;
    playerstate_t state;
    double waitingstart;
    int playerid;
    room_t* room;
} player_t;

static player_t players[MAX_PLAYERS];
static pthread_mutex_t players_mutex = PTHREAD_MUTEX_INITIALIZER;

// wait until framestart
// should put it somewhere else to avoid implement it both here and in client
static void waitframe(double framestart) {
    double remaining = FRAME_MS - (time_ms() - framestart);
    if (remaining > 0) { // sleep for negative time might cause error
        usleep((remaining * 1000));
    }
}

// when round end, reset the playinfo
// caller should holds room mutex to avoid error
static void resetround(room_t* room) {
    // get the
    gameinfo_t* curgame = &(room->gameinfo);
    // move ball to the center
    curgame->ball_x = curgame->window_width / 2.0;
    curgame->ball_y = curgame->window_height / 2.0;
    curgame->ball_spd = 12;

    // set initial angle of ball
    int angle = (int)(rand_r(&room->seed) % 91) - 45; // from -45 to 45
    curgame->ball_ang = angle + (rand_r(&room->seed) % 2 ? 180 : 0); // decide lunch ball left or right
    if (curgame->ball_ang < 0) {
        curgame->ball_ang += 360;
    } // prevent angle < 0

    curgame->ismoving = false; // stop ball from moving

    // reset paddles to center
    curgame->paddle_1_y = curgame->window_height / 2;
    curgame->paddle_2_y = curgame->window_height / 2;
    curgame->paddle_1_movedir = 0;
    curgame->paddle_2_movedir = 0;

    // restart the round few seconds later
    curgame->roundend = true;
    room->starttime = time_ms() + COUNTDOWN_MS;
}

// placeholder rating algorithm, replace later
// https://stackoverflow.com/questions/3599160/how-can-i-suppress-unused-parameter-warnings-in-c
// cool way suppressing warning
static void updaterating(room_t* room) {
    (void)room;
}

// end the game
// caller should holds room mutex
static void endgame(room_t* room) {
    room->gameinfo.gameend = true;
    room->gameinfo.roundend = true;
    updaterating(room);
}

// every time a thread quits the room, call this procedure, so the room will clean itself up
// if no thread is using it
// each thread releases its reference when it no longer needs the room
static void releaseroom(room_t* room) {
    pthread_mutex_lock(&room->mutex);
    room->users--; // not client, user is thread using this room
    bool destroy = (room->users == 0);
    pthread_mutex_unlock(&room->mutex);
    if (destroy) {
        pthread_mutex_destroy(&room->mutex);
        free(room);
    }
}

// update the room 30 times every second
static void* simulationworker(void* arg) {
    room_t* room = arg;
    while (true) {
        double framestart = time_ms();
        // lock room to update
        pthread_mutex_lock(&room->mutex);
        gameinfo_t* curgame = &room->gameinfo;
        if (curgame->gameend) { // if game already ends, quit loop
            pthread_mutex_unlock(&room->mutex);
            break;
        }
        room->ticks++;

        if (framestart >= room->starttime) { // if game already begins
            curgame->ismoving = true; // the ball should start moving
            curgame->roundend = false; // and countdown should disappear
            if (badpotato) { // bad potato mode, close prediction
                curgame->paddle_1_movedir = 0;
                curgame->paddle_2_movedir = 0;
            }
            simulator(curgame, 1); // run the game by 1 frame
            bool scored = false;
            if (curgame->ball_x + curgame->ball_radius < 0) { // ball hits left edge
                curgame->p2point++;
                scored = true;
            } else if (curgame->ball_x - curgame->ball_radius > curgame->window_width) { // ball hits right edge
                curgame->p1point++;
                scored = true;
            }
            if (curgame->p1point >= WIN_SCORE || curgame->p2point >= WIN_SCORE) {  // if anyone wins, end the game
                endgame(room);
            } else if (scored) { // scored but not win, reset playinfo and start next round
                resetround(room);
            }
        }
        curgame->tickcount = room->ticks;
        pthread_mutex_unlock(&room->mutex); // update completed, unlock the room
        waitframe(framestart); // and wait until next frame
    }
    releaseroom(room); // this worker quit the room
    return NULL;
}

// create a new room with two players
// caller should holds players_mutex
static int createroom(player_t* p1, player_t* p2) {
    room_t* room = calloc(1, sizeof(room_t));
    if (!room) { // failed to allocate memory
        return -1;
    }
    if (pthread_mutex_init(&room->mutex, NULL)) { // failed to initialize room lock
        free(room);
        return -1;
    }
    room->users = 3; // two socket threads (one per player) and one simulator using this room
    room->seed = time(NULL);
    room->rating[0] = p1->rating;
    room->rating[1] = p2->rating; // rating of two players
    room->lastp1sendtime = 0.0;
    room->lastp2sendtime = 0.0;
    gameinfo_t* curgame = &room->gameinfo; // assign game info of the room
    curgame->window_width = 800;
    curgame->window_height = 600;
    curgame->paddle_width = 20;
    curgame->paddle_height = 100;
    curgame->paddle_spd = 10;
    curgame->paddle_1_x = 40;
    curgame->paddle_2_x = 760;
    curgame->ball_radius = 8; // these informatioin will be passed to client later
    resetround(room);
    pthread_t worker;
    if (pthread_create(&worker, NULL, simulationworker, room)) { // worker for simulator
        pthread_mutex_destroy(&room->mutex);
        free(room);
        return -1;
    }
    pthread_detach(worker); // since it would never be joined back, detach it
    p1->room = room;
    p2->room = room;
    p1->playerid = 1;
    p2->playerid = 2;
    p1->state = PLAYING;
    p2->state = PLAYING; // some starting up process
    return 0;
}

// match two players awaiting
// caller should holds players_mutex
// implement is currently pick two players with longgest waiting time
static void matchmaking(void) {
    while (true) {
        player_t* p1 = NULL;
        player_t* p2 = NULL;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            player_t* curplayer = &players[i];
            if (!curplayer->connected || curplayer->state != WAITING) {
                continue;
            }
            if (!p1 || curplayer->waitingstart < p1->waitingstart) {
                p2 = p1;
                p1 = curplayer;
            } else if (!p2 || curplayer->waitingstart < p2->waitingstart) {
                p2 = curplayer;
            }
        }
        if (!p1 || !p2 || createroom(p1, p2) < 0) {
            return;
        }
    }
}

// a player left
static void disconnectplayer(player_t* player) {
    pthread_mutex_lock(&players_mutex);
    room_t* room = player->room;
    if (room) { // if room is not NULL (should compre to NULL to make this clear?)
        pthread_mutex_lock(&room->mutex); // lock the room
        if (!room->gameinfo.gameend) { // make opponent wins
            fprintf(stderr, "when game is still running\n"); // this line will follow line 251(if it works correctly)
            if (player->playerid == 1) {
                room->gameinfo.p2point = WIN_SCORE;
            } else {
                room->gameinfo.p1point = WIN_SCORE;
            }
            endgame(room);
        }
        pthread_mutex_unlock(&room->mutex);
        releaseroom(room); // one player quit room, so one socket thread quit room
    }
    close(player->fd); // delete the room
    *player = (player_t){0}; // should set all stuff to 0
    pthread_mutex_unlock(&players_mutex);
}

typedef struct networkarg {// existing player status
    bool * gameend;
    gameinfopkg_t pkg;
    player_t * player;
    pthread_mutex_t * gameendlock; // = PTHREAD_MUTEX_INITIALIZER;
    int * activehelper;
    pthread_mutex_t * helperlock;
    pthread_cond_t* helpercond;
    pthread_mutex_t * sendlock;
} networkarg_t;

static void* networkhelper(void * arg) {
    networkarg_t arguments = *((networkarg_t *)arg);
    free(arg);
    bool * gameend = arguments.gameend;
    pthread_mutex_t * gameendlock = arguments.gameendlock;
    int * activehelper = arguments.activehelper;
    pthread_mutex_t * helperlock = arguments.helperlock;
    pthread_mutex_t * sendlock = arguments.sendlock;
    pthread_cond_t * helpercond = arguments.helpercond;
    player_t * player = arguments.player;
    gameinfopkg_t curpkg = arguments.pkg;
    int templag = 0;
    if (potato) { // potato!
        pthread_mutex_lock(&potato_mutex);
        // generate random lag
        int sign = rand() % 3 - 1;
        if (lag >= MAXLAG - 10) {
            sign = -1;
        } else if(lag <= MINLAG + 10) {
            sign = 1;
        }
        lag = lag + (((rand() % 10) + 1) * sign);
        templag = lag;
        pthread_mutex_unlock(&potato_mutex);
        usleep(templag / 2 * 1000);
    }
    curpkg.serverreceive = time_ms();
    // double receivedtime = time_ms(); // get the time before processing

    gameinfo_t outgoinginfo = {};
    pthread_mutex_lock(&players_mutex); // lock room to detect player state is still matching or not
    if (player->state != PLAYING && curpkg.gameinfo.playerid == 0) {
        if (curpkg.gameinfo.cancel) {
            outgoinginfo.cancel = curpkg.gameinfo.cancel;
            player->state = IDLE;
        } else if (player->state == IDLE) { // not requesting cancel, so player wants to join matching
            player->state = WAITING;
            player->waitingstart = curpkg.serverreceive;
        }
        matchmaking();
    }
    room_t* room = player->room;
    if (room) { // room still exist
        pthread_mutex_lock(&room->mutex); // lock the room to move the paddle, and prepare sending pack current playinfo
        // lock here to prevent room being cleaned before user increment
        room->users++;
    }
    int playerid = player->playerid;
    outgoinginfo.rating = player->rating; // MUST be changed later, now there is no rating update process
    pthread_mutex_unlock(&players_mutex);

    if (room) { // room still exist
        gameinfo_t* curgameinfo = &room->gameinfo;
        // only accept the position of this player's paddle (not its opponent's paddle)
        bool updateflag = true;
        if (!curgameinfo->roundend && !curgameinfo->gameend) {
            if (playerid == 1) {
                if (room->lastp1sendtime < curpkg.clientsend) { // package not outdated
                    curgameinfo->paddle_1_y = curpkg.gameinfo.paddle_1_y;
                    curgameinfo->paddle_1_movedir = curpkg.gameinfo.paddle_1_movedir;
                    room->lastp1sendtime = curpkg.clientsend;
                } else {
                    updateflag = false;
                }
            } else {
                if (room->lastp2sendtime < curpkg.clientsend) { // package not outdated
                    curgameinfo->paddle_2_y = curpkg.gameinfo.paddle_2_y;
                    curgameinfo->paddle_2_movedir = curpkg.gameinfo.paddle_2_movedir;
                    room->lastp2sendtime = curpkg.clientsend;
                } else {
                    updateflag = false;
                }
            }
            // update the paddle's position based on delay
            // double delay = fmax(0.0, time_ms() - curpkg.clientsend - curpkg.lastoffsetms);
            // double delay = curpkg.gameinfo.lastdelayms;
            // int delayframes = (int)(delay / FRAME_MS); // round down delay ms into delay frame
            int delayframes = room->ticks - curpkg.gameinfo.tickcount;

            if (!badpotato && updateflag) { // if in badpotato mode or package is not newest, do not try to predict paddle position
                move_paddle(curgameinfo, delayframes, playerid); // predict paddle position based on paddle movement and delay
            }
        }
        

        outgoinginfo = * curgameinfo;
        outgoinginfo.playerid = playerid;
        outgoinginfo.rating = room->rating[playerid - 1]; // not really necessary now
        // double remaining = room->starttime - time_ms(); // send time till game start
        outgoinginfo.serverstarttime = room->starttime; // if game start, why sending time till game start?
        pthread_mutex_unlock(&room->mutex);
    }
    curpkg.serversend = time_ms(); // processing (mostly) completed, put processing time into sending package
    if (potato) { // potato!
        usleep(templag / 2 * 1000);
    }
    curpkg.gameinfo = outgoinginfo;
    pthread_mutex_lock(&players_mutex);
    int fd = player->fd;
    pthread_mutex_unlock(&players_mutex);
    pthread_mutex_lock(sendlock); // to prevent multiple helpers trying to send at the same time
    if (send_package(fd, curpkg) < 0) { // and send the package
        printf("a player meets network issue\n");
    }
     pthread_mutex_unlock(sendlock);

    if (room && outgoinginfo.gameend) { // game ends, clean up everything
        pthread_mutex_lock(gameendlock);
        * gameend = true;
        pthread_mutex_unlock(gameendlock);
    }
    if (room) {
        releaseroom(room); // release helper's reference
    }
    pthread_mutex_lock(helperlock);
    (* activehelper)--;
    pthread_cond_signal(helpercond);
    pthread_mutex_unlock(helperlock);
    return NULL;
}

// typedef struct networkarg {// existing player status
//     bool * gameend;
//     gameinfopkg_t pkg;
//     player_t * player;
//     pthread_mutex_t * gameendlock; // = PTHREAD_MUTEX_INITIALIZER;
//     int * activehelper;
//     pthread_mutex_t * helperlock;
//     pthread_cond_t* helpercond;
//     pthread_mutex_t * sendlock;
// } networkarg_t;

// network stuff
// as you can see in networkarg, the "creating a thread to send/receive package" idea completely ran out of control 
static void* networkworker(void* arg) {
    player_t* player = arg;
    pthread_mutex_t gameendlock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_t helperlock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_t sendlock = PTHREAD_MUTEX_INITIALIZER;
    pthread_cond_t helpercond = PTHREAD_COND_INITIALIZER;
    bool gameend = false;
    int activehelper = 0;
    while (true) {
        
        gameinfopkg_t incoming;
        int pkg;
        if ((pkg = receive_package(player->fd, &incoming)) < 0) { // disconnect from client
            if (pkg == -2) { // receive package of size 0, player disconnect
                printf("a player quit the room\n");
                break;
            } else {
                fprintf(stderr, "incorrect package size\n");
                continue; // if package size is incorrect, directly go to next iteration instead of handling it
            }
        } // receieve package from client

        pthread_mutex_lock(&gameendlock);
        bool ended = gameend; // save it so no need to lock it later
        pthread_mutex_unlock(&gameendlock);

        if (ended) {
            // wait until all helpers finished
            pthread_mutex_lock(&helperlock);
            while (activehelper != 0) {
                pthread_cond_wait(&helpercond, &helperlock);
            }
            pthread_mutex_unlock(&helperlock);

            pthread_mutex_lock(&players_mutex); // now remove player from the room
            room_t* room = player->room;
            if (room) {
                pthread_mutex_lock(&room->mutex);
                player->rating = room->rating[player->playerid - 1];
                pthread_mutex_unlock(&room->mutex);

                player->room = NULL; // clean up player status
                player->playerid = 0;
                player->state = IDLE;
                releaseroom(room); // and release room
            }
            pthread_mutex_unlock(&players_mutex);

            pthread_mutex_lock(&gameendlock);
            gameend = false;
            pthread_mutex_unlock(&gameendlock);
        }

        networkarg_t* arguments = malloc(sizeof(networkarg_t));
        *arguments = (networkarg_t){
            .gameend = &gameend,
            .pkg = incoming,
            .player = player,
            .gameendlock = &gameendlock,
            .activehelper = &activehelper,
            .helperlock = &helperlock,
            .helpercond = &helpercond,
            .sendlock = &sendlock
        };
        pthread_t network_thread;
        pthread_mutex_lock(&helperlock);
        activehelper++;
        pthread_mutex_unlock(&helperlock);
        if (pthread_create(&network_thread, NULL, networkhelper, arguments)) { // if create failed, roll back activehelper count, free argument
            pthread_mutex_lock(&helperlock);
            activehelper--;
            pthread_mutex_unlock(&helperlock);
            free(arguments);
        } else {
            pthread_detach(network_thread);
        }
    }


    shutdown(player->fd, SHUT_RDWR);
    // https://stackoverflow.com/questions/3589723/can-a-socket-be-closed-from-another-thread-when-a-send-recv-on-the-same-socket
    // basically prevent helper receive while trying to close

    pthread_mutex_lock(&helperlock);
    while (activehelper != 0) { // wait until all helpers done (to avoid helpers using dangling pointers)
        pthread_cond_wait(&helpercond, &helperlock);
    }
    pthread_mutex_unlock(&helperlock);

    disconnectplayer(player);

    pthread_mutex_destroy(&gameendlock);
    pthread_mutex_destroy(&helperlock);
    pthread_mutex_destroy(&sendlock);
    pthread_cond_destroy(&helpercond);

    return NULL;
}

// // network stuff
// // not being used, since it would block thread
// static void* networkworker_old(void* arg) {
//     player_t* player = arg;
//     while (true) {
//         gameinfopkg_t incoming;
//         int pkg;
//         if ((pkg = receive_package(player->fd, &incoming)) < 0) {
//             if (pkg == -2) { // receive package of size 0, player disconnect
//                 printf("a player quit the room\n");
//             } else {
//                 fprintf(stderr, "incorrect package size\n");
//             }
//             break;
//         } // receieve package from client
//         int templag = 0;
//         if (potato) { // potato!
//             pthread_mutex_lock(&potato_mutex);
//             // generate random lag
//             int sign = rand() % 3 - 1;
//             if (lag >= MAXLAG - 10) {
//                 sign = -1;
//             } else if(lag <= MINLAG + 10) {
//                 sign = 1;
//             }
//             lag = lag + (((rand() % 10) + 1) * sign);
//             templag = lag;
//             pthread_mutex_unlock(&potato_mutex);
//             usleep(templag / 2 * 1000);
//         }
//         double receivedtime = time_ms(); // get the time before processing
//         gameinfopkg_t outgoing = {};
//         pthread_mutex_lock(&players_mutex); // lock room to detect player state is still matching or not
//         if (player->state != PLAYING) {
//             if (incoming.gameinfo.cancel) {
//                 outgoing.gameinfo.cancel = incoming.gameinfo.cancel;
//                 player->state = IDLE;
//             } else if (player->state == IDLE) { // not requesting cancel, so player wants to join matching
//                 player->state = WAITING;
//                 player->waitingstart = receivedtime;
//             }
//             matchmaking();
//         }
//         room_t* room = player->room;
//         int playerid = player->playerid;
//         outgoing.gameinfo.rating = player->rating; // MUST be changed later, now there is no rating update process
//         pthread_mutex_unlock(&players_mutex);

//         if (room) { // room still exist
//             pthread_mutex_lock(&room->mutex); // lock the room to move the paddle, and prepare sending pack current playinfo
//             gameinfo_t* curgameinfo = &room->gameinfo;
//             // only accept the position of this player's paddle (not its opponent's paddle)
//             if (!curgameinfo->roundend && !curgameinfo->gameend) {
//                 if (playerid == 1) {
//                     curgameinfo->paddle_1_y = incoming.gameinfo.paddle_1_y;
//                     curgameinfo->paddle_1_movedir = incoming.gameinfo.paddle_1_movedir;
//                 } else {
//                     curgameinfo->paddle_2_y = incoming.gameinfo.paddle_2_y;
//                     curgameinfo->paddle_2_movedir = incoming.gameinfo.paddle_2_movedir;
//                 }
//                 // update the paddle's position based on delay client sent
//                 double delay = incoming.gameinfo.lastdelayms;
//                 int delayframes = (int)(delay / FRAME_MS); // round down delay ms into delay frame

//                 if (!badpotato) {
//                     move_paddle(curgameinfo, delayframes, playerid); // predict paddle position based on paddle movement and delay
//                 }
//             }
            

//             outgoing.gameinfo = *curgameinfo;
//             outgoing.gameinfo.playerid = playerid;
//             outgoing.gameinfo.rating = room->rating[playerid - 1]; // not really necessary now
//             double remaining = room->starttime - time_ms(); // send time till game start
//             outgoing.gameinfo.timetillstart = remaining > 0 && !curgameinfo->gameend ? remaining : 0; // if game start, why sending time till game start?
//             pthread_mutex_unlock(&room->mutex);
//         }
//         outgoing.calctime = time_ms() - receivedtime; // processing (mostly) completed, put processing time into sending package
//         if (potato) { // potato!
//             usleep(templag / 2 * 1000);
//         }
//         if (send_package(player->fd, outgoing) < 0) { // and send the package
//             printf("a player meets network issue\n");
//             break; //if failed to send package, this player has disconnected, kick them out
//         }

//         if (room && outgoing.gameinfo.gameend) { // game ends, clean up everything
//             pthread_mutex_lock(&players_mutex);
//             player->rating = outgoing.gameinfo.rating;
//             player->room = NULL;
//             player->playerid = 0;
//             player->state = IDLE;
//             pthread_mutex_unlock(&players_mutex);
//             releaseroom(room);
//         }
//     }
//     disconnectplayer(player); // and kick out player from the room
//     return NULL;
// }


// display the room of the first player without changing its gameinfo
// test function, should only activated if potato mode is on
// majoriry of code directly comes from client 
static void* displayroom(void* arg) {
    renderinfo_t initialrender = {.window_width = 800, .window_height = 600};
    if (display_init(initialrender) == -1) {
        return NULL;
    }

    // update render information every frame
    while (true) {
        double framestart = time_ms();
        gameinfo_t gameinfo_temp = {0};
        double remaining = 0;

        pthread_mutex_lock(&players_mutex); // lock before reading the player's room
        room_t* room = players[0].room; // use first player's room
        bool hasroom = room != NULL;
        if (hasroom) {
            pthread_mutex_lock(&room->mutex);
            gameinfo_temp = room->gameinfo; // temp gameinfo, display those information, so it won't block network when displaying
            remaining = room->starttime - time_ms(); // remaining time till game start
            pthread_mutex_unlock(&room->mutex);
        }
        pthread_mutex_unlock(&players_mutex);

        int countdown = remaining > 0 ? (int)ceil(remaining / 1000.0) : 0; // should use ceiling for countdown, otherwise countdown will ends earlier

        rend_action_t action = NONE;
        if (hasroom) { // actually render the room
            renderinfo_t renderinfo = convertrender(1.0, gameinfo_temp);
            action = display_update(renderinfo, countdown);
        } else {
            action = display_update(initialrender, 0);
        }

        if (action == QUIT) { // exit render when quit
            break;
        }
        waitframe(framestart);
    }
    display_close();
    return NULL;
}

int main(int argc, char** argv) {
    potato = false;
    if (argc == 3) { // test mode, manually adds a lag
        if (strcmp(argv[2], "potato") != 0 && strcmp(argv[2], "badpotato") != 0) { // potato server
            fprintf(stderr, "Usage: %s <port number>\n", argv[0]);
            exit(1);
        } else if (strcmp(argv[2], "potato") == 0){ // potato!
            pthread_t display_thread;
            if (pthread_create(&display_thread, NULL, displayroom, NULL) == 0) {
                pthread_detach(display_thread);
            }
            printf("[WARNING] Potato detected.\n");
            printf("Replacing network infrastructure with a potato...\n");
            usleep(2000000);
            printf("Server is now powered by a potato.\n");
            printf("Performance degradation enabled successfully.\n");
            pthread_mutex_lock(&potato_mutex);
            potato = true;
            lag = INITLAG;
            pthread_mutex_unlock(&potato_mutex);
        } else { // even worse, bad potato!
            pthread_t display_thread;
            if (pthread_create(&display_thread, NULL, displayroom, NULL) == 0) {
                pthread_detach(display_thread);
            }
            printf("[WARNING] Bad potato detected.\n");
            printf("Replacing network infrastructure with a bad potato...\n");
            usleep(2000000);
            printf("Server is now powered by a bad potato.\n");
            printf("Potato sprouting detected. Performance optimization has been abandoned.\n");
            pthread_mutex_lock(&potato_mutex);
            potato = true;
            lag = INITLAG;
            badpotato = true;
            pthread_mutex_unlock(&potato_mutex);
        }
    }else if (argc != 2) {
        fprintf(stderr, "Usage: %s <port number>\n", argv[0]);
        exit(1);
    }

    unsigned short port = atoi(argv[1]);
    int server_socket_fd = server_socket_open(&port);
    if (server_socket_fd == -1) {
        perror("Server socket was not opened");
        exit(EXIT_FAILURE);
    }
    if (listen(server_socket_fd, MAX_PLAYERS)) {
        perror("listen failed");
        close(server_socket_fd);
        exit(EXIT_FAILURE);
    }



    printf("Server listening on port %hu\n", port);
    while (true) {
        int fd;
        if ((fd = server_socket_accept(server_socket_fd)) < 0) {
            fprintf(stderr, "listen failed");
            continue; // accept failed should not stops server from trying to restart
        }
        pthread_mutex_lock(&players_mutex); // new player, lock players when adding it to players
        printf("new player joined server\n");
        player_t* curplayer = NULL;
        for (int i = 0; i < MAX_PLAYERS; i++) {
            if (!players[i].connected) {
                curplayer = &players[i];
                break;
            }
        }
        if (!curplayer) { // if curplayer is NULL, no room for new player, close fd immediatly
            close(fd);
        } else {
            *curplayer = (player_t){.connected = true, .fd = fd, .rating = 1000, .state = IDLE}; // initialize a new player
            pthread_t worker;
            if (pthread_create(&worker, NULL, networkworker, curplayer)) { // if create thread failed
                close(fd);
                *curplayer = (player_t){0};
            } else {
                pthread_detach(worker);
            }
        }
        pthread_mutex_unlock(&players_mutex);
    }
}
