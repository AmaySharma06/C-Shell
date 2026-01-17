CC = gcc

CFLAGS = -Wall -Wextra -g -Iinclude

TARGET = shell.out

SRCS = $(wildcard src/main.c \
                  src/shell_input/*.c \
                  src/shell_intrinsics/*.c)

VPATH = src src/shell_input src/shell_intrinsics

OBJS = $(notdir $(SRCS:.c=.o))

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(TARGET) $(OBJS)

.PHONY: all clean