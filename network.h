#if !defined(NETWORKINFO_H)
#define NETWORKINFO_H
#include "ponglogic.h"

typedef struct gameinfopkg {
    gameinfo_t gameinfo;

    double lastoffsetms;
    double clientsend;
    double serverreceive;
    double serversend;
}gameinfopkg_t;

// send a package across a socket.
int send_package(int fd, gameinfopkg_t gameinfopkg);

// receive a package from a socket.
int receive_package(int fd, gameinfopkg_t * gameinfopkg);

double time_ms(void);

#endif