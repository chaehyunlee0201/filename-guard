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

all: build/precheck_demo build/precheck_ui_demo

build/precheck_demo: build/scan.o build/similarity.o build/search.o build/precheck.o build/precheck_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/precheck_ui_demo: build/scan.o build/similarity.o build/search.o build/precheck.o build/precheck_ui.o build/precheck_ui_demo.o build/compare.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

all: build/file_ops_demo

build/file_ops_demo: build/file_ops.o build/file_ops_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

all: build/compare_demo

build/compare_demo: build/compare.o build/compare_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

all: build/relations_demo

build/relations_demo: build/relations.o build/relations_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

all: build/filename_guard


build/filename_guard: build/scan.o build/similarity.o build/search.o build/precheck.o build/precheck_ui.o build/file_ops.o build/compare.o build/relations.o build/filename_guard.o build/watcher.o build/confusion_map.o build/file_quiz.o build/visualization.o build/visualization_relations.o

>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@


.PHONY: test-integration

test-integration: build/filename_guard
>python3 tests/test_integration.py

test: test-integration

all: build/watcher_demo

build/watcher_demo: build/watcher.o build/watcher_demo.o build/scan.o build/search.o build/similarity.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

all: build/confusion_map_demo

build/confusion_map_demo: build/scan.o build/similarity.o build/compare.o build/confusion_map.o build/confusion_map_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

.PHONY: test-confusion-map

test-confusion-map: build/confusion_map_demo build/filename_guard
>python3 tests/test_confusion_map.py

test: test-confusion-map

all: build/file_quiz_demo

build/file_quiz_demo: build/scan.o build/file_quiz.o build/file_quiz_demo.o
>$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

.PHONY: test-file-quiz

test-file-quiz: build/file_quiz_demo build/filename_guard
>python3 tests/test_file_quiz.py

test: test-file-quiz

.PHONY: test-visualization

test-visualization: build/filename_guard
>python3 tests/test_visualization.py

test: test-visualization

.PHONY: test-final-flow

test-final-flow: build/filename_guard
>python3 tests/test_final_flow.py

test: test-final-flow
