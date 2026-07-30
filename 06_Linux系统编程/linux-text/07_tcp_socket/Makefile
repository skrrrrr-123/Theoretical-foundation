CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := tcp_socket
SRC := tcp_socket.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	@./$(TARGET) server 18888 & server_pid=$$!; \
		sleep 0.2; \
		./$(TARGET) client 127.0.0.1 18888 "hello from client"; \
		wait $$server_pid

clean:
	rm -f $(TARGET)

.PHONY: all run clean

