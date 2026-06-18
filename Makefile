CC = clang
CFLAGS = -g -Wall 

TARGET = MerlinsBrew
SRCS = main.c
OBJS = ${SRCS:.c=.o}
LIBS = -lSDL2 -lSDL2_image


all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LIBS)
 
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

clean: 
	rm -f $(TARGET) $(OBJS)

