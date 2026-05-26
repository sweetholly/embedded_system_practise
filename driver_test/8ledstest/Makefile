CC := $(CROSS_COMPILE)gcc
LD := $(CROSS_COMPILE)ld


CFLAGS = 
LDFLAGS = -static

all: 8ledstest

8ledstest: 8ledstest.c
	$(CC) $(CFLAGS) -o 8ledstest 8ledstest.c $(LDFLAGS)

clean:
	rm 8ledstest.o 8ledstest
