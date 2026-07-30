CC ?= gcc
CPPFLAGS += -Iinclude -D_POSIX_C_SOURCE=200809L
CFLAGS ?= -Wall -Wextra -Wpedantic -std=c11 -O2 -g
CFLAGS += -MMD -MP

TARGET := temperature_monitor
SRC := \
	src/main.c \
	src/app_config.c \
	src/sensor.c \
	src/logger.c
OBJ := $(SRC:.c=.o)
DEP := $(OBJ:.o=.d)

PREFIX ?= /opt
DESTDIR ?=

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

src/%.o: src/%.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

demo: $(TARGET)
	sh scripts/run_demo.sh ./$(TARGET) config/app.conf

install: $(TARGET)
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/etc
	install -m 755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/
	install -m 644 config/app.conf \
		$(DESTDIR)$(PREFIX)/etc/temperature_monitor.conf

clean:
	rm -f $(TARGET) $(OBJ) $(DEP)

-include $(DEP)

.PHONY: all demo install clean

