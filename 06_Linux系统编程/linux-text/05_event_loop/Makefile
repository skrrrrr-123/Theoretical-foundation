CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := event_loop
SRC := event_loop.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET) 5

clean:
	rm -f $(TARGET)

.PHONY: all run clean

