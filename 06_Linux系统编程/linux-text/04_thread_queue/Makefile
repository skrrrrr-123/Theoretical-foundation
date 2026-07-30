CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
LDLIBS ?= -pthread
TARGET := thread_queue
SRC := thread_queue.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

run: $(TARGET)
	./$(TARGET) 20

clean:
	rm -f $(TARGET)

.PHONY: all run clean

