CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := unix_socket
SRC := unix_socket.c
SOCKET_PATH := /tmp/linux_text_demo.sock

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	@./$(TARGET) server $(SOCKET_PATH) & server_pid=$$!; \
		sleep 0.2; \
		./$(TARGET) client $(SOCKET_PATH) "get device status"; \
		wait $$server_pid

clean:
	rm -f $(TARGET) $(SOCKET_PATH)

.PHONY: all run clean

