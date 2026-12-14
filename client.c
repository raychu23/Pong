#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <math.h>
#include "ponglogic.h"
#include "pongrender.h"
#include "network.h"
#include "socket.h"

#define FRAME_MS (1000.0 / 30.0) // target: 30fps


// possible states for client
typedef enum clientstate {
    MAIN, MATCHING, GAME, RESULT, EXIT
} clientstate_t;

static gameinfo_t gameinfo;
static clientstate_t state = MAIN; // initial state should be in main page
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static double delayms = 0;
static double starttime = 0;
static bool badpotato = false;
static int lastpkgtick = 0;

static pthread_mutex_t networklock = PTHREAD_MUTEX_INITIALIZER;
double curlastoffsetms = 0.0;
bool offsetinit = false;
// too many globals



// // no longer used, waiting for an incoming message before sending a response severely limits the message exchange rate
// // exchange data package with server
// // modfing delay to return delay, return value would be status
// // if 0, success; if -1, incorrect package size or recv error; if -2, disconnected
// int exchangepackage (int fd, gameinfo_t* gameinfo, double * inputdelay) {
//     double sendtime = time_ms();
//     int ret1 = 0;
//     int ret2 = 0;
//     ret1 = send_package(fd, (gameinfopkg_t) {* gameinfo, 0});
    
//     gameinfopkg_t newgameinfopkg;
//     ret2 = receive_package(fd, &newgameinfopkg);


//     if (ret1 == -2 || ret2 == -2) { // if disconnected or send/received failed, delay is not trustworthy, so don't modify it
//         return -2;
//     } else if (ret1 == -1 || ret2 == -1) {
//         if (ret2 == 0) { // returned package is fine, use it to modify current gameinfo
//             pthread_mutex_lock(&mutex);
//             *gameinfo = newgameinfopkg.gameinfo;
//             pthread_mutex_unlock(&mutex);
//         }
//         return -1;
//     }
//     // everything is normal
//     double receievetime = time_ms();
//     double delay = (receievetime - sendtime - newgameinfopkg.calctime) / 2;
//     pthread_mutex_lock(&mutex);
//     *gameinfo = newgameinfopkg.gameinfo;
//     *inputdelay  = fmax(0.0, delay); // delay should not be smaller than 0
//     pthread_mutex_unlock(&mutex);
//     return 0;
// }

// wait until framestart
static void waitframe(double framestart) {
    double remaining = FRAME_MS - (time_ms() - framestart);
    if (remaining > 0) { // sleep for negative time might cause error
        usleep((remaining * 1000));
    }
}






// // old version, no longer used, since it depends on exchange package and thus have poor message exchange rate
// // network worker only send/accept package from server, and use those information to update gameinfo
// static void* networkworker_old(void* arg) {
//     int* fdptr = (int*) arg;
//     int fd = * fdptr;
//     while (true) {
//         pthread_mutex_lock(&mutex); // lock the gameinfo/state before getting game state
//         while (state == MAIN || state == RESULT) { // standard way to implement wait, no need to send/recceieve package in main page and result page
//             pthread_cond_wait(&cond, &mutex);
//         }
//         if (state == EXIT) { // game ends, return
//             pthread_mutex_unlock(&mutex);
//             return NULL;
//         }

//         // send and get information from server
//         gameinfo_t incoming = gameinfo;
//         bool cancelling = incoming.cancel; // package needs to include information whether user decide to cancel matching or not
//         pthread_mutex_unlock(&mutex);

//         double framestart = time_ms();
//         double delay = 0.0;
//         int pkg = exchangepackage(fd, &incoming, &delay); // exchange package with server here
//         double receivedtime = time_ms();
//         if (pkg < 0) { // if pkg < 0, error occurs, handle it
//             if (pkg == -2) { // disconnect with server, return
//                 pthread_mutex_lock(&mutex);
//                 state = EXIT;
//                 pthread_mutex_unlock(&mutex);
//                 fprintf(stderr, "server disconnected\n");
//                 return NULL;
//             } else { // incorrect package size
//                 fprintf(stderr, "send/receive incorrect package size\n");
//             }
//         }

//         // processing received package
//         int delayframes = (int)(delay / FRAME_MS); // round down delay ms into delay frame
//         // incoming.paddle_1_movedir = 0;
//         // incoming.paddle_2_movedir = 0; // simulator does not need these information, input purely comes from player input
//         if (!incoming.roundend && !incoming.gameend && incoming.playerid != 0 
//             && incoming.timetillstart <= 0 && delayframes > 0 && !cancelling) { // check some information, if nothing wierd happend, simulate the game based on delay
//             if (!badpotato) { // bad potato mode should not have prediction
//                 simulator(&incoming, delayframes);
//             }
//         }

//         pthread_mutex_lock(&mutex); // since if game starts, state will be overwrite into game, so check if player quit before overwriting
//         if (state == EXIT) {
//             pthread_mutex_unlock(&mutex);
//             return NULL;
//         }
//         delayms = delay; // realign global with fresh information
//         if (cancelling) { // if player decide to cancel quit, go back to main
//             gameinfo.cancel = false;
//             state = MAIN;
//         } else {
//             // preserve the latest local paddle position and input during gameplay (so it can be used to overwrite the package information, it is the only thing client holds)
//             if (state == GAME && !incoming.roundend) {
//                 if (incoming.playerid == 1) { // use current paddle information to overwrite package paddle information
//                     incoming.paddle_1_y = gameinfo.paddle_1_y;
//                     incoming.paddle_1_movedir = gameinfo.paddle_1_movedir;
//                 } else if (incoming.playerid == 2) {
//                     incoming.paddle_2_y = gameinfo.paddle_2_y;
//                     incoming.paddle_2_movedir = gameinfo.paddle_2_movedir;
//                 }
//             }
//             if (incoming.roundend) { // if round ends, reset those paddles
//                 if (incoming.playerid == 1) {
//                     incoming.paddle_1_y = incoming.window_height / 2;
//                 } else if (incoming.playerid == 2) {
//                     incoming.paddle_2_y = incoming.window_height / 2;
//                 }
//             }

//             // make sure during sending/receiving process, there is no new cancelling request ignored
//             incoming.cancel = gameinfo.cancel;
//             incoming.lastdelayms = delay; // so server will receive the delay next time receiving package
//             // the actual update
//             gameinfo = incoming;

//             if (incoming.timetillstart > 0) {
//                 starttime = receivedtime + incoming.timetillstart - delay;
//                 if (state == MATCHING) {
//                     state = GAME;
//                 }
//             }
//             if (incoming.gameend) {
//                 state = RESULT;
//             }
//         }
//         pthread_mutex_unlock(&mutex); // and finally unlock
//         // the reason unlock all the way down here is avoiding situation that render side overwrite information between receiving information and update

//         waitframe(framestart); // amd wait until next tick
//     }
// }

// input must be malloced fd
static void* sendworker(void* arg) {
    int* fdptr = (int*) arg;
    int fd = *fdptr;
    free(fdptr);
    while (true) {
        pthread_mutex_lock(&mutex); // lock the gameinfo/state before getting game state
        while (state == MAIN || state == RESULT) { // standard way to implement wait, no need to send package in main page and result page
            pthread_cond_wait(&cond, &mutex);
        }
        if (state == EXIT) { // game ends, return
            pthread_mutex_unlock(&mutex);
            return NULL;
        }
        double framestart = time_ms();
        // send and get information from server
        gameinfo_t sendinginfo = gameinfo;
        bool cancelling = sendinginfo.cancel; // package needs to include information whether user decide to cancel matching or not
        pthread_mutex_unlock(&mutex);
        gameinfopkg_t sendpkg;
        pthread_mutex_lock(&networklock); // lock offset before reading it
        sendpkg = (gameinfopkg_t){.gameinfo = sendinginfo, .clientsend = time_ms(), .lastoffsetms = curlastoffsetms};
        pthread_mutex_unlock(&networklock);
        send_package(fd, sendpkg); // this could fail, but ignoring failing message is intended, just send the package in next frame if it failed
        waitframe(framestart);
    }
}

// input must be malloced fd
static void* receiveworker(void* arg) {
    int* fdptr = (int*) arg;
    int fd = *fdptr;
    free(fdptr);
    while(true) {
        pthread_mutex_lock(&mutex); // lock the gameinfo/state before getting game state
        while (state == MAIN || state == RESULT) { // standard way to implement wait, no need to receive package in main page and result page
            pthread_cond_wait(&cond, &mutex);
        }
        if (state == EXIT) { // game ends, return
            pthread_mutex_unlock(&mutex);
            return NULL;
        }

        pthread_mutex_unlock(&mutex);

        gameinfopkg_t incoming;

        int pkg;
        if ((pkg = receive_package(fd, &incoming)) < 0) {
            if (pkg == -2) { // disconnect with server, exit
                pthread_mutex_lock(&mutex);
                state = EXIT;
                pthread_cond_broadcast(&cond); // wake up sendworker
                pthread_mutex_unlock(&mutex);
                fprintf(stderr, "server disconnected\n");
                
                return NULL;
            } else { // incorrect package size
                fprintf(stderr, "send/receive incorrect package size\n");
                continue;
            }
        }

        gameinfo_t curinfo = incoming.gameinfo;

        // use ttp to get delay and clock offset
        double clientreceive = time_ms(); 
        double curdelay = (clientreceive - incoming.clientsend - (incoming.serversend - incoming.serverreceive)) / 2;
        if (curdelay < 0) { // if delay < 0, something wrong with the package
            continue;
        }
        double curoffset = incoming.serverreceive - incoming.clientsend - curdelay;

        pthread_mutex_lock(&networklock);
        if(!offsetinit) {
            curlastoffsetms = curoffset;
            offsetinit = true;
        } else {
            double diff = curoffset - curlastoffsetms;
            curlastoffsetms = curlastoffsetms + diff * ((fmax(1.0, 1000.0 - curdelay)) / 1000.0) * 0.2;
        }
        double updatedoffset = curlastoffsetms; // will be used later to save a mutex lock
        double packageage = fmax(0.0, clientreceive + updatedoffset - incoming.serversend); // estimate package age using clock offset from ttp
        pthread_mutex_unlock(&networklock);

        pthread_mutex_lock(&mutex);
        delayms = curdelay;
        if (curinfo.tickcount < lastpkgtick) { // this package is not newest package, do not update gameinfo
            pthread_mutex_unlock(&mutex);
            continue;
        }
        lastpkgtick = curinfo.tickcount;
        pthread_mutex_unlock(&mutex);

        int delayframes = (int)(packageage / FRAME_MS); // get delay frame based on package age
        if (!curinfo.roundend && !curinfo.gameend && curinfo.playerid != 0 
            && curinfo.serverstarttime <= clientreceive + updatedoffset && delayframes > 0 && !curinfo.cancel) { // check some information, if nothing wierd happend, simulate the game based on delay
            if (!badpotato) { // bad potato mode should not have prediction
                simulator(&curinfo, delayframes);
            }
        }

        pthread_mutex_lock(&mutex);
        if (state == EXIT) { // since if game starts, state will be overwrite into game, so check if player quit before overwriting
            pthread_mutex_unlock(&mutex);
            return NULL;
        }

        if (!badpotato && state == GAME && gameinfo.ismoving && curinfo.roundend &&
            !curinfo.gameend && curinfo.serverstarttime == gameinfo.serverstarttime) { // edge case, after client decides to launch the ball, if received a package with roundend=true and init pos would drag ball to init pos without it
            pthread_mutex_unlock(&mutex);
            continue;
        }

        if (curinfo.cancel) { // if server decide to cancel match, go back to main
            gameinfo.cancel = false;
            state = MAIN;
        } else {
            // preserve the latest local paddle position and input during gameplay (so it can be used to overwrite the package information, it is the only thing client holds)
            if (state == GAME && !curinfo.roundend) {
                if (curinfo.playerid == 1) { // use current paddle information to overwrite package paddle information
                    curinfo.paddle_1_y = gameinfo.paddle_1_y;
                    curinfo.paddle_1_movedir = gameinfo.paddle_1_movedir;
                } else if (curinfo.playerid == 2) {
                    curinfo.paddle_2_y = gameinfo.paddle_2_y;
                    curinfo.paddle_2_movedir = gameinfo.paddle_2_movedir;
                }
            }
            if (curinfo.roundend) { // if round ends, reset those paddles
                if (curinfo.playerid == 1) {
                    curinfo.paddle_1_y = curinfo.window_height / 2;
                } else if (curinfo.playerid == 2) {
                    curinfo.paddle_2_y = curinfo.window_height / 2;
                }
            }

            // make sure during sending/receiving process, there is no new cancelling request ignored
            curinfo.cancel = gameinfo.cancel;
            // the actual update
            gameinfo = curinfo;

            if (curinfo.serverstarttime > 0) { // countdown until game start?
                starttime = curinfo.serverstarttime - updatedoffset;
                if (state == MATCHING) { // if serverstarttime > 0, already in room
                    state = GAME;
                }
            }

            if (curinfo.gameend) {
                state = RESULT;
            }
        }
        pthread_mutex_unlock(&mutex); // and finally unlock
    }
}

// static void* networkworker(void* arg) {
//     int* fdptr = (int*) arg;
//     int fd = * fdptr;
//     while (true) {
//         pthread_mutex_lock(&mutex); // lock the gameinfo/state before getting game state
//         while (state == MAIN || state == RESULT) { // standard way to implement wait, no need to send/recceieve package in main page and result page
//             pthread_cond_wait(&cond, &mutex);
//         }
//         if (state == EXIT) { // game ends, return
//             pthread_mutex_unlock(&mutex);
//             return NULL;
//         }

//         // send and get information from server
//         gameinfo_t incoming = gameinfo;
//         bool cancelling = incoming.cancel; // package needs to include information whether server decide to cancel matching or not
//         pthread_mutex_unlock(&mutex);

//         double framestart = time_ms();
//         double delay = 0.0;
//         int pkg = exchangepackage(fd, &incoming, &delay); // exchange package with server here
//         double receivedtime = time_ms();
//         if (pkg < 0) { // if pkg < 0, error occurs, handle it
//             if (pkg == -2) { // disconnect with server, return
//                 pthread_mutex_lock(&mutex);
//                 state = EXIT;
//                 pthread_mutex_unlock(&mutex);
//                 fprintf(stderr, "server disconnected\n");
//                 return NULL;
//             } else { // incorrect package size
//                 fprintf(stderr, "send/receive incorrect package size\n");
//             }
//         }

//         // processing received package
//         int delayframes = (int)(delay / FRAME_MS); // round down delay ms into delay frame
//         // incoming.paddle_1_movedir = 0;
//         // incoming.paddle_2_movedir = 0; // simulator does not need these information, input purely comes from player input
//         if (!incoming.roundend && !incoming.gameend && incoming.playerid != 0 
//             && incoming.timetillstart <= 0 && delayframes > 0 && !cancelling) { // check some information, if nothing wierd happend, simulate the game based on delay
//             if (!badpotato) { // bad potato mode should not have prediction
//                 simulator(&incoming, delayframes);
//             }
//         }

//         pthread_mutex_lock(&mutex); // since if game starts, state will be overwrite into game, so check if player quit before overwriting
//         if (state == EXIT) {
//             pthread_mutex_unlock(&mutex);
//             return NULL;
//         }
//         delayms = delay; // realign global with fresh information
//         if (cancelling) { // if server decide to cancel match, go back to main
//             gameinfo.cancel = false;
//             state = MAIN;
//         } else {
//             // preserve the latest local paddle position and input during gameplay (so it can be used to overwrite the package information, it is the only thing client holds)
//             if (state == GAME && !incoming.roundend) {
//                 if (incoming.playerid == 1) { // use current paddle information to overwrite package paddle information
//                     incoming.paddle_1_y = gameinfo.paddle_1_y;
//                     incoming.paddle_1_movedir = gameinfo.paddle_1_movedir;
//                 } else if (incoming.playerid == 2) {
//                     incoming.paddle_2_y = gameinfo.paddle_2_y;
//                     incoming.paddle_2_movedir = gameinfo.paddle_2_movedir;
//                 }
//             }
//             if (incoming.roundend) { // if round ends, reset those paddles
//                 if (incoming.playerid == 1) {
//                     incoming.paddle_1_y = incoming.window_height / 2;
//                 } else if (incoming.playerid == 2) {
//                     incoming.paddle_2_y = incoming.window_height / 2;
//                 }
//             }

//             // make sure during sending/receiving process, there is no new cancelling request ignored
//             incoming.cancel = gameinfo.cancel;
//             incoming.lastdelayms = delay; // so server will receive the delay next time receiving package
//             // the actual update
//             gameinfo = incoming;

//             if (incoming.timetillstart > 0) {
//                 starttime = receivedtime + incoming.timetillstart - delay;
//                 if (state == MATCHING) {
//                     state = GAME;
//                 }
//             }
//             if (incoming.gameend) {
//                 state = RESULT;
//             }
//         }
//         pthread_mutex_unlock(&mutex); // and finally unlock
//         // the reason unlock all the way down here is avoiding situation that render side overwrite information between receiving information and update

//         waitframe(framestart); // amd wait until next tick
//     }
// }

// main, simuilation / render process is also here
int main(int argc, char** argv) {
    if (argc == 6) { // test mode, manually adds a lag
        if (strcmp(argv[5], "badpotato") != 0) {
            fprintf(stderr, "Usage: %s server port upkey downkey\n", argv[0]); // throw error message
            exit(1);
        } else {
            badpotato = true;
        }
    }else if (argc != 5) { // get command line arguments
        fprintf(stderr, "Usage: %s server port upkey downkey\n", argv[0]);
        exit(1);
    }
    char* server = argv[1];
    unsigned short port = atoi(argv[2]);
    char* upbtn = argv[3];
    char* downbtn = argv[4];

    // connect to server
    // this part of code basically comes from p2plab
    int fd = socket_connect(server, port);
    if (fd == -1) {
        perror("Connection failed");
        exit(EXIT_FAILURE); // if connection failed, just exit
    }

    double matchingtime = 0;
    int oldrating = gameinfo.rating;

    renderinfo_t initialrender = {.window_width = 800, .window_height = 600};
    if (display_init(initialrender) == -1) {
        close(fd);
        exit(EXIT_FAILURE);
    }

    // create a helper procedure handling with network stuff
    pthread_t send_thread; 
    pthread_t receive_thread; // create two threads handling network

    int* sendfd = malloc(sizeof(int));
    int* receivefd = malloc(sizeof(int)); // malloc space for them (should change this?)
    *sendfd = fd; 
    *receivefd = fd; 

    if (pthread_create(&send_thread, NULL, sendworker, sendfd)) { // create send worker, if failed, free and exit
        free(sendfd);
        free(receivefd);
        close(fd);
        display_close();
        exit(EXIT_FAILURE);
    }

    if (pthread_create(&receive_thread, NULL, receiveworker, receivefd)) { // create receive worker, if failed, free and exit
        free(receivefd);
        pthread_mutex_lock(&mutex);
        state = EXIT;
        pthread_cond_broadcast(&cond);
        pthread_mutex_unlock(&mutex); // send thread has been created, so have to tell it to stop and close

        shutdown(fd, SHUT_RDWR); // prevent send from sending
        pthread_join(send_thread, NULL);
        close(fd);
        display_close();
        exit(EXIT_FAILURE);
    } //changed

    // update render information every frame
    while (true) {
        double framestart = time_ms();
        int movedir = getkeyboardaction(upbtn, downbtn);

        pthread_mutex_lock(&mutex); // lock before updating
        clientstate_t currentstate = state;
        double remaining = starttime - time_ms(); // remaining time till game start
        int countdown = remaining > 0 ? (int)ceil(remaining / 1000.0) : 0; // should use ceiling for countdown, otherwise countdown will ends earlier


        if (currentstate == GAME) { // simulate by one frame
            gameinfo.ismoving = starttime > 0 && remaining <= 0 && !gameinfo.gameend; // update ismoving based on starting time
            if (gameinfo.ismoving) { // if ball is moving, shut down count down page
                gameinfo.roundend = false;
            }

            if (gameinfo.roundend) {
                if (gameinfo.playerid == 1) {
                    gameinfo.paddle_1_y = gameinfo.window_height / 2;
                } else if (gameinfo.playerid == 2) {
                    gameinfo.paddle_2_y = gameinfo.window_height / 2;
                }
            } else if (countdown == 0) {
                // gameinfo.paddle_1_movedir = gameinfo.playerid == 1 ? movedir : 0;
                // gameinfo.paddle_2_movedir = gameinfo.playerid == 2 ? movedir : 0;
                if (gameinfo.playerid == 1) {
                    gameinfo.paddle_1_movedir = movedir;
                } else if (gameinfo.playerid == 2) {
                    gameinfo.paddle_2_movedir = movedir;
                }
                simulator(&gameinfo, 1);
            }
        }


        gameinfo_t gameinfo_temp = gameinfo; // temp gameinfo, display those information, so it won't block network when displaying
        double delay = delayms;
        pthread_mutex_unlock(&mutex);

        rend_action_t action = NONE;
        if (currentstate == EXIT) { // render ui based on status
            break;
        } else if (currentstate == MAIN) {
            action = display_main(gameinfo_temp.rating);
        } else if (currentstate == MATCHING) {
            action = display_matching((time_ms() - matchingtime) / 1000.0);
        } else if (currentstate == GAME) {
            renderinfo_t renderinfo = convertrender(1.0, gameinfo_temp);
            renderinfo.delayms = (int)delay;
            action = display_update(renderinfo, countdown);
        } else if (currentstate == RESULT) {
            bool win = gameinfo_temp.playerid == 1 ? gameinfo_temp.p1point > gameinfo_temp.p2point : gameinfo_temp.p2point > gameinfo_temp.p1point; // ternary operator again
            action = display_result(win, gameinfo_temp.p1point, gameinfo_temp.p2point, oldrating, gameinfo_temp.rating);
        }

        pthread_mutex_lock(&mutex); // lock the mutex, and decide what's next state
        if (action == QUIT) {
            state = EXIT;
            pthread_cond_broadcast(&cond); // tell all threads they should turn themselves off
        } else if (action == PLAY && (state == MAIN || state == RESULT)) {
            oldrating = gameinfo.rating;
            gameinfo = (gameinfo_t){0};
            gameinfo.rating = oldrating;
            lastpkgtick = 0;
            starttime = 0;
            matchingtime = time_ms();
            state = MATCHING;
            pthread_cond_broadcast(&cond); // tell all threads they should start updating
        } else if (action == CANCEL && state == MATCHING) {
            gameinfo.cancel = true;
        } else if (action == MENU && state == RESULT) {
            state = MAIN;
        }
        pthread_mutex_unlock(&mutex);
        waitframe(framestart);
    }

    // clean up everything and end
    shutdown(fd, SHUT_RDWR);
    pthread_join(send_thread, NULL);
    pthread_join(receive_thread, NULL); // join back helper threads
    close(fd);
    display_close();
    pthread_cond_destroy(&cond);
    pthread_mutex_destroy(&mutex);
    pthread_mutex_destroy(&networklock); //changed
    return 0;
}

// // main, simuilation / render process is also here
// int main(int argc, char** argv) {
//     if (argc == 6) { // test mode, manually adds a lag
//         if (strcmp(argv[5], "badpotato") != 0) {
//             fprintf(stderr, "Usage: %s server port upkey downkey\n", argv[0]); // throw error message
//             exit(1);
//         } else {
//             badpotato = true;
//         }
//     }else if (argc != 5) { // get command line arguments
//         fprintf(stderr, "Usage: %s server port upkey downkey\n", argv[0]);
//         exit(1);
//     }
//     char* server = argv[1];
//     unsigned short port = atoi(argv[2]);
//     char* upbtn = argv[3];
//     char* downbtn = argv[4];

//     // connect to server
//     // this part of code basically comes from p2plab
//     int sd = socket_connect(server, port);
//     if (sd == -1) {
//         perror("Connection failed");
//         exit(EXIT_FAILURE); // if connection failed, just exit
//     }

//     double matchingtime = 0;
//     int oldrating = gameinfo.rating;

//     renderinfo_t initialrender = {.window_width = 800, .window_height = 600};
//     if (display_init(initialrender) == -1) {
//         close(sd);
//         exit(EXIT_FAILURE);
//     }

//     // create a helper procedure handling with network stuff
//     pthread_t network_thread;
//     pthread_create(&network_thread, NULL, networkworker, (void*)&sd);

//     // update render information every frame
//     while (true) {
//         double framestart = time_ms();
//         int movedir = getkeyboardaction(upbtn, downbtn);

//         pthread_mutex_lock(&mutex); // lock before updating
//         clientstate_t currentstate = state;
//         double remaining = starttime - time_ms(); // remaining time till game start
//         int countdown = remaining > 0 ? (int)ceil(remaining / 1000.0) : 0; // should use ceiling for countdown, otherwise countdown will ends earlier


//         if (currentstate == GAME) { // simulate by one frame
//             if (gameinfo.roundend) {
//                 if (gameinfo.playerid == 1) {
//                     gameinfo.paddle_1_y = gameinfo.window_height / 2;
//                 } else if (gameinfo.playerid == 2) {
//                     gameinfo.paddle_2_y = gameinfo.window_height / 2;
//                 }
//             } else if (countdown == 0) {
//                 // gameinfo.paddle_1_movedir = gameinfo.playerid == 1 ? movedir : 0;
//                 // gameinfo.paddle_2_movedir = gameinfo.playerid == 2 ? movedir : 0;
//                 if (gameinfo.playerid == 1) {
//                     gameinfo.paddle_1_movedir = movedir;
//                 } else if (gameinfo.playerid == 2) {
//                     gameinfo.paddle_2_movedir = movedir;
//                 }
//                 simulator(&gameinfo, 1);
//             }
//         }


//         gameinfo_t gameinfo_temp = gameinfo; // temp gameinfo, display those information, so it won't block network when displaying
//         double delay = delayms;
//         pthread_mutex_unlock(&mutex);

//         rend_action_t action = NONE;
//         if (currentstate == EXIT) { // render ui based on status
//             break;
//         } else if (currentstate == MAIN) {
//             action = display_main(gameinfo_temp.rating);
//         } else if (currentstate == MATCHING) {
//             action = display_matching((time_ms() - matchingtime) / 1000.0);
//         } else if (currentstate == GAME) {
//             renderinfo_t renderinfo = convertrender(1.0, gameinfo_temp);
//             renderinfo.delayms = (int)delay;
//             action = display_update(renderinfo, countdown);
//         } else if (currentstate == RESULT) {
//             bool win = gameinfo_temp.playerid == 1 ? gameinfo_temp.p1point > gameinfo_temp.p2point : gameinfo_temp.p2point > gameinfo_temp.p1point; // ternary operator again
//             action = display_result(win, gameinfo_temp.p1point, gameinfo_temp.p2point, oldrating, gameinfo_temp.rating);
//         }

//         pthread_mutex_lock(&mutex); // lock the mutex, and decide what's next state
//         if (action == QUIT) {
//             state = EXIT;
//             pthread_cond_signal(&cond);
//         } else if (action == PLAY && (state == MAIN || state == RESULT)) {
//             oldrating = gameinfo.rating;
//             gameinfo = (gameinfo_t){0};
//             gameinfo.rating = oldrating;
//             starttime = 0;
//             matchingtime = time_ms();
//             state = MATCHING;
//             pthread_cond_signal(&cond);
//         } else if (action == CANCEL && state == MATCHING) {
//             gameinfo.cancel = true;
//         } else if (action == MENU && state == RESULT) {
//             state = MAIN;
//         }
//         pthread_mutex_unlock(&mutex);
//         waitframe(framestart);
//     }

//     // clean up everything and end
//     shutdown(sd, SHUT_RDWR);
//     pthread_join(network_thread, NULL);
//     close(sd);
//     display_close();
//     pthread_cond_destroy(&cond);
//     pthread_mutex_destroy(&mutex);
//     return 0;
// }
