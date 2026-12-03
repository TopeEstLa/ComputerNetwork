CC = gcc
CFLAGS1 = -g
CFLAGS2 = -g -D_DEBUG
CFLAGS = $(CFLAGS2)

all: hub host router

hub: hub.o utils.o dist-vec.o
	$(CC) $(CFLAGS) hub.o utils.o dist-vec.o -o hub

host: host.o utils.o dist-vec.o
	$(CC) $(CFLAGS) host.o utils.o dist-vec.o -o host

router: router.o utils.o dist-vec.o
	$(CC) $(CFLAGS) router.o utils.o dist-vec.o -o router

clean:
	rm -f .lan* *.o hub host router