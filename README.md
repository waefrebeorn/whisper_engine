# wb_whisper — C11 ASR slot (whisper-cli backend)

**C11 automatic speech recognition** — wraps [whisper.cpp](https://github.com/ggerganov/whisper.cpp)
through the distiller-c11 `ai.c`/`ai.h` ASR slot pattern: feed mono 16-bit PCM,
transcribe, get text. Caller frees the transcript.

Uses **whisper.cpp tiny.en-q5_1** (31 MB, community-made quantized model pack)
as the default recognizer — the lightest whisper model that compiles and runs on
a 2012 Intel i5-4260U (2c/4t, no AVX2, 8 GB RAM, Big Sur, clang 13).

## What it is

A C11 ASR slot — an opaque `wb_whisper_asr` struct with three operations:

```c
wb_whisper_asr *wb_whisper_asr_create(model, cli, sample_rate);
int wb_whisper_asr_feed(asr, pcm, nframes);        // feed mono 16-bit PCM
char *wb_whisper_asr_transcribe(asr);               // shell out to whisper-cli, return text
void wb_whisper_asr_free(asr);                       // free transcript + slot
const char *wb_whisper_asr_last(asr);               // last transcript (owned by slot)
```

This is the **exact same API shape** as the distiller-c11 `asr` slot in
`ai.c`/`ai.h` — feed PCM → transcribe → get text. Swap the backend by changing
the recognizer callback; here the recognizer shells out to `whisper-cli`.

## Why whisper-cli (subprocess) not libwhisper (linked)

Phase 1 ships captions NOW with zero new dependencies. The C11 wrapper shells
out to the already-built `whisper-cli` binary. No new linking, no new build
system integration. The video editor calls `wb_whisper_asr_transcribe()` and
gets text back.

Phase 2 (future) can link `libwhisper.dylib` directly for lower latency — the
whisper.cpp build already produced it.

Phase 3 (user's ultimate goal) is to SLERM the whisper forward pass in pure C11
on top of WuBuMath's slermed JAX core + SIMD substrate — a drop-in replacement
for the whisper-cli recognizer callback.

## Model

**tiny.en-q5_1** — 31 MB on disk, ~273 MB RAM at runtime. Quantized Q5_1
(floating point, higher precision than Q4_0). English-only, 39M parameters.

Why this model:
- **Lightest viable** community-made quantized whisper model that transcribes
  English acceptably
- **Fits in RAM** on an 8 GB machine with room to spare
- **6× real-time** on the i5-4260U (2c/4t, no AVX2) — acceptable for offline
  export step, not for live
- **~7.6% WER** on LibriSpeech test-clean — usable for draft captions that get
  reviewed; sloppy for final captions without manual review

Better models (base.en-q5_1 at 57 MB, base.en at 142 MB) are available if the
user wants better quality at the cost of speed and disk.

## Build

```bash
# Prerequisites: whisper.cpp built at /Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli
# and tiny.en-q5_1 model at /Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin

cc -std=c11 -O2 -Wall -I. -o wb_whisper_test wb_whisper_test.c wb_whisper.c -lm
```

The paths are baked into `wb_whisper.h` as defaults (`WHISPER_CLI`,
`WHISPER_MODEL`, `WHISPER_SR=16000`). Override at compile time:

```bash
cc -std=c11 -DWHISPER_CLI=/path/to/whisper-cli \
   -DWHISPER_MODEL=/path/to/model.bin -o my_app my_app.c wb_whisper.c -lm
```

## Usage

```c
#include "wb_whisper.h"
#include <stdio.h>

int main(void) {
    /* 1. Create ASR slot */
    wb_whisper_asr *asr = wb_whisper_asr_create(WHISPER_MODEL, WHISPER_CLI, WHISPER_SR);
    if (!asr) { fprintf(stderr, "FAIL\n"); return 1; }

    /* 2. Feed mono 16-bit PCM at 16000 Hz */
    int16_t pcm[16000];  /* 1 second of audio */
    /* ... fill pcm ... */
    wb_whisper_asr_feed(asr, pcm, 16000);

    /* 3. Transcribe — shells out to whisper-cli */
    char *text = wb_whisper_asr_transcribe(asr);
    if (text) {
        printf("Transcript: %s\n", text);
        free(text);
    }

    /* 4. Free */
    wb_whisper_asr_free(asr);
    return 0;
}
```

## The captions pipeline (full end-to-end)

For the **video editor's automatic captions feature**:

```
ffmpeg -i video.mp4 -vn -ac 1 -ar 16000 -c:a pcm_s16le audio.wav
    → extract mono 16kHz 16-bit PCM from video

wb_whisper_asr_feed(asr, pcm, nframes)
wb_whisper_asr_transcribe(asr) → "And so my fellow Americans..."

ffmpeg -i video.mp4 -vf subtitles=output.srt -c:a copy captioned.mp4
    → burn SRT captions into video
```

The C11 wrapper handles step 2: read the WAV PCM, feed to ASR slot, transcribe,
get text, write SRT. Steps 1 and 3 are ffmpeg (already on the system at
`~/.local/bin/ffmpeg` version 9.0.1-tessus).

## Test

```bash
# Extract JFK's inaugural address PCM, feed to C11 ASR slot, transcribe, write SRT
ffmpeg -i samples/jfk.wav -f s16le -ac 1 -ar 16000 - 2>/dev/null > /tmp/jfk.pcm
./wb_whisper_test /tmp/jfk.pcm /tmp/jfk.srt
cat /tmp/jfk.srt
```

Expected output:
```
1
00:00:00,000 --> 00:00:11,000
And so my fellow Americans ask not what your country can do for you. Ask what you can do for your country.
```

## Performance (measured on this iMac)

| Audio length | Wall time | Real-time factor |
|---|---|---|
| 11.0 sec (JFK) | 1.68 sec | 6.5× |
| 3.0 sec (test tone) | 1.16 sec | 3.9× |
| 1.0 sec (test tone) | ~0.6 sec | 1.7× |

For a 3-minute (180 sec) video: estimated **30-45 seconds** transcription
time. Acceptable for an offline export step.

## Design notes

**Honest empty state:** if no PCM fed, `wb_whisper_asr_transcribe()` returns NULL.
No fabricated transcripts. If whisper-cli fails, returns an error string — the
caller can decide what to do.

**PCM buffer grows dynamically:** `asr_feed` reallocs the internal buffer as
needed. For a 3-minute video at 16 kHz mono 16-bit: 180 × 16000 × 2 = 5.76 MB —
well within the default 16384-frame initial cap (which grows as needed).

**The recognizer is a subprocess:** `system()` call to whisper-cli. This is
deliberate for Phase 1 — no new linking, no new build deps. The C11 wrapper
writes a temp WAV, calls whisper-cli, reads the .txt output, cleans up.

**SRT generation:** the wrapper returns plain text. The caller writes SRT with
timestamps. For proper word-level timestamps, whisper-cli's `-osrt` flag produces
them directly — the C11 wrapper can read the .srt file instead of .txt in a
future enhancement.

## Files

```
whisper_engine/
├── wb_whisper.h        # public API + default paths
├── wb_whisper.c        # ASR slot implementation (whisper-cli subprocess)
├── wb_whisper_test.c   # test program (reads PCM from file, transcribes, writes SRT)
├── Makefile            # build + test
├── test_pipeline.sh    # end-to-end pipeline demo script
└── README.md           # this file
```

## Roadmap

- **Phase 1 (NOW):** whisper-cli subprocess wrapper. Ships captions.
- **Phase 2:** link libwhisper.dylib directly. Lower latency, no temp files.
- **Phase 3:** SLERM whisper forward pass in pure C11 on WuBuMath substrate.
  Drop-in replacement for the whisper-cli recognizer callback. This is the
  user's ultimate goal — own the whole stack, no third party.

## License

WaefreBeorn Umbrella License v3.0 — same as the rest of the WuBu/WaefreBeorn
ecosystem. whisper.cpp itself is MIT-licensed ( GMBH/ggml-org); the C11 wrapper
is WaefreBeorn Umbrella v3.0.
