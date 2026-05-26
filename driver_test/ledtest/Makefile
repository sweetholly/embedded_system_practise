CC := $(CROSS_COMPILE)gcc

CFLAGS :=
LDFLAGS := -static

TARGET := ledtest
OBJS := led_test.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

led_test.o: led_test.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(TARGET) $(OBJS)