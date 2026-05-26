CC := $(CROSS_COMPILE)gcc

CFLAGS = 
LDFLAGS = -static

all: hellodrvtest

hellodrvtest: hellodrvtest.o
	$(CC) $(LDFLAGS) -o hellodrvtest hellodrvtest.o

hellodrvtest: hellodrvtest.c
	$(CC) $(CFLAGS) -o hellodrvtest -c hellodrvtest.c

clean:
	rm hellodrvtest.o hellodrvtest
