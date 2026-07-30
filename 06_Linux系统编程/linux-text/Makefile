CC ?= gcc
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g

SUBDIRS := \
	01_hello \
	02_fileio \
	03_process \
	04_thread_queue \
	05_event_loop \
	06_shared_memory \
	07_tcp_socket \
	08_udp_heartbeat \
	09_serial_port \
	10_inotify_config \
	11_unix_socket \
	12_supervisor

all:
	@set -e; for dir in $(SUBDIRS); do \
		echo "==== building $$dir ===="; \
		$(MAKE) -C $$dir CC="$(CC)" CFLAGS="$(CFLAGS)"; \
	done

clean:
	@set -e; for dir in $(SUBDIRS); do \
		$(MAKE) -C $$dir clean; \
	done

test: all
	@set -e; for dir in $(SUBDIRS); do \
		echo "==== running $$dir ===="; \
		$(MAKE) -C $$dir run; \
	done

.PHONY: all clean test
