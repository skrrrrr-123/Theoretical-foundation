CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := serial_port
SRC := serial_port.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	@echo "This example needs a real serial device."
	@echo "Example: ./$(TARGET) /dev/ttyS1 115200 'AT'"

clean:
	rm -f $(TARGET)

.PHONY: all run clean

