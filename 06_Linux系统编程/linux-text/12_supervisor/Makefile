CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := supervisor
SRC := supervisor.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET) 2 -- /bin/sh -c 'echo "[demo child] running"; exit 1' || test $$? -eq 1

clean:
	rm -f $(TARGET)

.PHONY: all run clean

