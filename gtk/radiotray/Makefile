CC = gcc
CFLAGS = -Wall -Wextra -O2 $(shell pkg-config --cflags gtk+-3.0 appindicator3-0.1 libnotify cairo)
LDFLAGS = $(shell pkg-config --libs gtk+-3.0 appindicator3-0.1 libnotify cairo) -lm

TARGET = radiotray
SRC = radiotray.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
