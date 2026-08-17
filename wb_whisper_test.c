/* wb_whisper_test.c — C11 ASR slot test.
 *
 * Reads PCM from a file, feeds to the ASR slot, transcribes via whisper-cli,
 * and writes an SRT caption file. Demonstrates the full distiller-c11 ASR slot
 * pattern (feed PCM → transcribe → get text → burn captions).
 *
 * Build: cc -std=c11 -O2 -Wall -I. -o wb_whisper_test wb_whisper_test.c wb_whisper.c -lm
 */

#include "wb_whisper.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int write_srt(const char *path, const char *text, int duration_ms) {
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    fprintf(f, "1\n00:00:00,000 --> %02d:%02d:%02d,%03d\n%s\n",
            duration_ms / 3600000, (duration_ms / 60000) % 60,
            (duration_ms / 1000) % 60, duration_ms % 1000, text);
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    const char *pcm_path = "/tmp/wb_jfk_pcm.bin";
    const char *srt_path = "/tmp/wb_whisper_caption.srt";

    if (argc > 1) pcm_path = argv[1];
    if (argc > 2) srt_path = argv[2];

    printf("=== C11 ASR SLOT TEST (whisper-cli backend) ===\n\n");

    /* 1. Create ASR slot (distiller-c11 pattern) */
    wb_whisper_asr *asr = wb_whisper_asr_create(WHISPER_MODEL, WHISPER_CLI, WHISPER_SR);
    if (!asr) { printf("FAIL: create\n"); return 1; }
    printf("[OK] ASR slot: model=%s cli=%s rate=%u Hz\n\n",
           WHISPER_MODEL, WHISPER_CLI, WHISPER_SR);

    /* 2. Read PCM from file */
    FILE *f = fopen(pcm_path, "rb");
    if (!f) { printf("FAIL: open %s\n", pcm_path); wb_whisper_asr_free(asr); return 1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    int16_t *pcm = malloc((size_t)sz);
    if (!pcm) { printf("FAIL: malloc\n"); fclose(f); wb_whisper_asr_free(asr); return 1; }
    size_t nread = fread(pcm, (size_t)sz, 1, f);
    fclose(f);
    if (nread != 1) { printf("FAIL: fread\n"); free(pcm); wb_whisper_asr_free(asr); return 1; }
    size_t nframes = sz / 2;
    printf("[OK] Read %zu frames (%ld bytes) from %s\n\n", nframes, sz, pcm_path);

    /* 3. Feed to ASR slot */
    if (wb_whisper_asr_feed(asr, pcm, nframes) != 0) {
        printf("FAIL: feed\n"); free(pcm); wb_whisper_asr_free(asr); return 1;
    }
    printf("[OK] Fed %zu frames to ASR slot\n\n", nframes);
    free(pcm);

    /* 4. Transcribe — shells out to whisper-cli */
    printf("Transcribing (whisper-cli tiny.en-q5_1, 4 threads)...\n");
    char *text = wb_whisper_asr_transcribe(asr);
    if (!text) {
        printf("FAIL: transcribe returned NULL\n");
        wb_whisper_asr_free(asr);
        return 1;
    }
    printf("[OK] Transcript (%zu chars):\n  \"%s\"\n\n", strlen(text), text);

    /* 5. Write SRT caption file */
    int dur_ms = (int)(nframes / (WHISPER_SR / 1000));
    if (write_srt(srt_path, text, dur_ms) == 0) {
        printf("[OK] SRT caption written to %s (%d ms duration)\n\n", srt_path, dur_ms);
    } else {
        printf("FAIL: write_srt\n");
    }

    /* 6. Show last transcript (owned by slot, don't free) */
    printf("[OK] wb_whisper_asr_last(): \"%s\"\n\n", wb_whisper_asr_last(asr));

    /* 7. Cleanup — wb_whisper_asr_free frees the transcript too */
    wb_whisper_asr_free(asr);

    printf("=== TEST COMPLETE ===\n");
    return 0;
}
