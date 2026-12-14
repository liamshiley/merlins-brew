CC = gcc
CFLAGS = -g -Wall 

TARGET = MerlinsBrew
SRCS = main.c leaderboard.c
OBJS = ${SRCS:.c=.o}
LIBS = -lSDL2 -lSDL2_image -lSDL2_ttf -lcurl -lcjson
RM = rm -f

# Windows: use the MSYS2 mingw64 toolchain, which is where SDL2 is installed
ifeq ($(OS),Windows_NT)
SHELL = cmd.exe
MINGW = C:/msys64/mingw64/bin
export PATH := $(MINGW);$(PATH)
CC = $(MINGW)/gcc.exe
TARGET = MerlinsBrew.exe
LIBS = -lmingw32 -lSDL2main -lSDL2 -lSDL2_image -lSDL2_ttf -lcurl -lcjson
RM = del /Q /F
endif

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)
 
%.o: %.c leaderboard.h
	$(CC) $(CFLAGS) -c $< -o $@

clean: 
	$(RM) $(TARGET) $(OBJS)

.PHONY: all clean
