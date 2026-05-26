CC := $(CROSS_COMPILE)gcc
LD := $(CROSS_COMPILE)ld


CFLAGS = 
LDFLAGS = -static

all: lcdtest

lcdtest: lcdtest.c
	$(CC) $(CFLAGS) -o lcdtest lcdtest.c $(LDFLAGS)

clean:
	rm lcdtest.o lcdtest
