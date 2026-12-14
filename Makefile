CC := clang
CFLAGS := -g -Wall -Wextra -pthread
SDLFLAGS := $(shell sdl2-config --cflags)
SDLLIBS := $(shell sdl2-config --libs) -lSDL2_ttf
# https://stackoverflow.com/questions/36434663/sdl-ttf-undefined-reference-to-ttf-init
LDLIBS := -lm -pthread

all: client server

client: client.c ponglogic.c pongrender.c network.c ponglogic.h pongrender.h network.h socket.h
	$(CC) $(CFLAGS) $(SDLFLAGS) -o client client.c ponglogic.c pongrender.c network.c $(SDLLIBS) $(LDLIBS)

server: server.c ponglogic.c pongrender.c network.c ponglogic.h pongrender.h network.h socket.h
	$(CC) $(CFLAGS) $(SDLFLAGS) -o server server.c ponglogic.c pongrender.c network.c $(SDLLIBS) $(LDLIBS)

clean:
	rm -f client server