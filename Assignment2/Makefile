CC = gcc
CFLAGS1 = -g
CFLAGS2 = -g -D_DEBUG
CFLAGS = $(CFLAGS2)

all: hub host router

hub: hub.o utils.o dist-vec.o
	gcc $(CFLAGS) -lnsl hub.o utils.o dist-vec.o -o hub

host: host.o utils.o dist-vec.o
	gcc $(CFLAGS) -lnsl host.o utils.o dist-vec.o -o host

router: router.o utils.o dist-vec.o
	gcc $(CFLAGS) -lnsl router.o utils.o dist-vec.o -o router

clean:
	rm -f .lan* *.o hub host router