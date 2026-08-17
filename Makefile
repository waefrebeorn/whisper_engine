CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra
WHISPER_CLI ?= /Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli
WHISPER_MODEL ?= /Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin

# Paths baked into wb_whisper.h as defaults; override via -D if needed.

all: wb_whisper_test

wb_whisper_test: wb_whisper_test.c wb_whisper.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test: wb_whisper_test
	./wb_whisper_test

clean:
	rm -f wb_whisper_test

.PHONY: all test clean
