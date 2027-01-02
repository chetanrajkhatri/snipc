CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -O2
SRCS    = src/main.c src/http.c src/router.c src/store.c src/ui.c src/util.c
TARGET  = snipc

ifeq ($(OS),Windows_NT)
  LDFLAGS = -lws2_32
  TARGET  = snipc.exe
  TEST_BIN = test_snipc.exe
else
  TEST_BIN = test_snipc
endif

.PHONY: all clean run test

all: $(TARGET)

$(TARGET): $(SRCS) src/http.h src/router.h src/store.h src/ui.h src/util.h
	$(CC) $(CFLAGS) -o $(TARGET) $(SRCS) $(LDFLAGS)

test: tests/test_snipc.c src/store.c src/util.c src/store.h src/util.h
	$(CC) $(CFLAGS) -o $(TEST_BIN) tests/test_snipc.c src/store.c src/util.c
	./$(TEST_BIN)

run: $(TARGET)
	./$(TARGET) 8080

clean:
	rm -f snipc snipc.exe test_snipc test_snipc.exe data/links.db.tmp
