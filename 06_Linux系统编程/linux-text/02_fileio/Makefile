CC      = gcc
CFLAGS  = -Wall -Wextra -g
TARGET  = fileio
SRC     = fileio.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all run clean
