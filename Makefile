CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -O2
SRCS    = src/main.c src/http.c src/router.c src/store.c src/util.c
TARGET  = snipc

ifeq ($(OS),Windows_NT)
  LDFLAGS = -lws2_32
  TARGET  = snipc.exe
endif

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(SRCS) src/http.h src/router.h src/store.h src/util.h
	$(CC) $(CFLAGS) -o $(TARGET) $(SRCS) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET) 8080

clean:
	rm -f snipc snipc.exe data/links.db.tmp
