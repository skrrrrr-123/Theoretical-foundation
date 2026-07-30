CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
TARGET := inotify_config
SRC := inotify_config.c
CONFIG := /tmp/linux_text_config.conf

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	@printf 'server_ip=192.168.1.10\nport=8000\ninterval_ms=1000\n' > $(CONFIG); \
		./$(TARGET) $(CONFIG) 2 & watcher_pid=$$!; \
		sleep 0.2; \
		printf 'server_ip=192.168.1.20\nport=9000\ninterval_ms=500\n' > $(CONFIG); \
		sleep 0.2; \
		printf 'server_ip=192.168.1.30\nport=10000\ninterval_ms=250\n' > $(CONFIG); \
		wait $$watcher_pid; \
		rm -f $(CONFIG)

clean:
	rm -f $(TARGET)

.PHONY: all run clean

