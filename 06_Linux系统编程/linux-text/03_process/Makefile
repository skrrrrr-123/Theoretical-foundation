CC      = gcc
CFLAGS  = -Wall -Wextra -g
TARGET  = process
SRC     = process.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET) 1
	./$(TARGET) 2
	./$(TARGET) 3
	./$(TARGET) 4

clean:
	rm -f $(TARGET)

.PHONY: all run clean
