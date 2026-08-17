CC      ?= cc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra
WHISPER_CLI ?= /Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli
WHISPER_MODEL ?= /Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin

# The whisper-cli binary path is baked into wb_whisper.c at compile time
# via -DWHISPER_CLI="..." -DWHISPER_MODEL="..." if you want to override.

all: wb_whisper_test

wb_whisper_test: wb_whisper_test.c wb_whisper.c
	$(CC) $(CFLAGS) -o $@ $^ -lm

test: wb_whisper_test
	./wb_whisper_test

clean:
	rm -f wb_whisper_test

.PHONY: all test clean
