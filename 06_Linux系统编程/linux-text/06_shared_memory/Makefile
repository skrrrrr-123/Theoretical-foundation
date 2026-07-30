CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
LDLIBS ?= -pthread -lrt
TARGET := shared_memory
SRC := shared_memory.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

run: $(TARGET)
	./$(TARGET) --cleanup || true
	./$(TARGET) writer "sensor value=42"
	./$(TARGET) reader
	./$(TARGET) --cleanup

clean:
	rm -f $(TARGET)

.PHONY: all run clean

