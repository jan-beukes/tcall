CFLAGS = -Wall -Wextra -ggdb
LIBS = -lm -lpthread

all: tcall

tcall: main.c miniaudio.o
	cc $(CFLAGS) -o tcall $^ $(LIBS)

miniaudio.o: miniaudio.c
	cc $(CFLAGS) -c miniaudio.c
