.RECIPEPREFIX := >

CC = gcc
CPPFLAGS = -Iinclude
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
DEPFLAGS = -MMD -MP

.PHONY: all test

all: build/scan_demo build/search_demo

build:
>mkdir -p build

build/%.o: src/%.c | build
>$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

build/scan_demo: build/scan.o build/scan_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/search_demo: build/scan.o build/similarity.o build/search.o build/search_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/test_similarity: src/similarity.c tests/test_similarity.c include/similarity.h | build
>$(CC) $(CPPFLAGS) $(CFLAGS) src/similarity.c tests/test_similarity.c $(LDFLAGS) $(LDLIBS) -o $@

test: build/test_similarity
>./build/test_similarity

-include $(wildcard build/*.d)
