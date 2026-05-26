CC := $(CROSS_COMPILE)gcc
LD := $(CROSS_COMPILE)ld


CFLAGS = 
LDFLAGS = -static

all: 7segtest

7segtest: 7segtest.c
	$(CC) $(CFLAGS) -o 7segtest 7segtest.c $(LDFLAGS)

clean:
	rm 7segtest.o 7segtest
