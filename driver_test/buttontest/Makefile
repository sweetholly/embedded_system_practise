CC := $(CROSS_COMPILE)gcc

CFLAGS = 
LDFLAGS = -static

all: buttontest

buttontest: buttontest.o
	$(CC) $(LDFLAGS) -o buttontest buttontest.o

buttontest: buttontest.c
	$(CC) $(CFLAGS) -o buttontest -c buttontest.c

clean:
	rm buttontest.o buttontest
