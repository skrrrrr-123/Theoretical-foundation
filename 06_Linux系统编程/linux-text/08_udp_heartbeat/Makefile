CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := udp_heartbeat
SRC := udp_heartbeat.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	@./$(TARGET) server 19999 3 & server_pid=$$!; \
		sleep 0.2; \
		./$(TARGET) client 127.0.0.1 19999 3; \
		wait $$server_pid

clean:
	rm -f $(TARGET)

.PHONY: all run clean

