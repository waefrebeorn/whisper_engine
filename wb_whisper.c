/* wb_whisper.c — C11 ASR slot wrapper around whisper-cli.
 * Implements the distiller-c11 ai.c/ai.h ASR pattern.
 * The recognizer shells out to whisper-cli to transcribe a temp WAV.
 * Requires -otxt -osrt flags for whisper-cli to produce output files.
 */

#include "wb_whisper.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

#ifndef WHISPER_TMP
#define WHISPER_TMP "/tmp/wb_whisper_tmp.wav"
#endif

struct wb_whisper_asr {
    char *model_path;
    char *cli_path;
    uint32_t sample_rate;
    int16_t *pcm_buf;
    size_t pcm_nframes;
    size_t pcm_cap;
    char *last_transcript;
};

static int write_wav(const char *path, const int16_t *pcm,
                     size_t nframes, int sr) {
    if (!pcm || nframes == 0 || nframes > 10000000) return -1;
    size_t data_bytes = nframes * 2;
    if (data_bytes / 2 != nframes) return -1;

    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "wb_whisper: fopen %s: %s\n", path, strerror(errno));
        return -1;
    }

    uint8_t hdr[44];
    uint32_t chunk_size = 36 + (uint32_t)data_bytes;
    uint32_t byte_rate = (uint32_t)sr * 2;

    memcpy(hdr, "RIFF", 4);
    memcpy(hdr+4, &chunk_size, 4);
    memcpy(hdr+8, "WAVE", 4);
    memcpy(hdr+12, "fmt ", 4);
    memcpy(hdr+16, &(uint32_t){16}, 4);
    memcpy(hdr+20, &(uint16_t){1}, 2);
    memcpy(hdr+22, &(uint16_t){1}, 2);
    memcpy(hdr+24, &(uint32_t){sr}, 4);
    memcpy(hdr+28, &byte_rate, 4);
    memcpy(hdr+32, &(uint16_t){2}, 2);
    memcpy(hdr+34, &(uint16_t){16}, 2);
    memcpy(hdr+36, "data", 4);
    memcpy(hdr+40, &data_bytes, 4);

    if (fwrite(hdr, 1, 44, f) != 44) {
        fclose(f); return -1;
    }
    size_t w = fwrite(pcm, 2, nframes, f);
    if (w != nframes) { fclose(f); return -1; }
    fflush(f); fclose(f);
    return 0;
}

static char *run_whisper(const char *wav_path, const char *model,
                         const char *cli) {
    char cmd[2048];
    int n = snprintf(cmd, sizeof(cmd),
        "\"%s\" -m \"%s\" -f \"%s\" -t 4 -nt -otxt -osrt -of /tmp/wb_whisper_out > /dev/null 2>&1",
        cli, model, wav_path);
    if (n < 0 || (size_t)n >= sizeof(cmd))
        return strdup("[command too long]");

    fprintf(stderr, "wb_whisper: running: %s\n", cmd);
    int ret = system(cmd);
    if (ret != 0) return strdup("[whisper-cli failed]");

    FILE *f = fopen("/tmp/wb_whisper_out.txt", "r");
    if (!f) {
        f = fopen("/tmp/wb_whisper_out.vtt", "r");
        if (!f) return strdup("[whisper output not found]");
    }
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0) { fclose(f); return strdup("[empty]"); }

    char *text = malloc((size_t)len + 1);
    if (!text) { fclose(f); return strdup("[malloc]"); }
    size_t nr = fread(text, 1, (size_t)len, f);
    text[nr] = '\0';
    fclose(f);

    while (nr > 0 && (text[nr-1]=='\n'||text[nr-1]=='\r'||text[nr-1]==' '))
        text[--nr] = '\0';

    fprintf(stderr, "wb_whisper: transcript (%zu chars): \"%s\"\n", nr, text);

    unlink("/tmp/wb_whisper_out.txt");
    unlink("/tmp/wb_whisper_out.vtt");
    unlink("/tmp/wb_whisper_out.srt");
    unlink("/tmp/wb_whisper_out.lrc");
    unlink("/tmp/wb_whisper_out.csv");
    unlink("/tmp/wb_whisper_out.json");
    unlink("/tmp/wb_whisper_out.json.full");
    return text;
}

wb_whisper_asr *wb_whisper_asr_create(const char *model,
                                       const char *cli,
                                       uint32_t sr) {
    if (!model || !cli || sr == 0) return NULL;
    wb_whisper_asr *a = calloc(1, sizeof(*a));
    if (!a) return NULL;
    a->model_path = strdup(model);
    a->cli_path = strdup(cli);
    a->sample_rate = sr;
    a->pcm_cap = 16384;
    return a;
}

void wb_whisper_asr_free(wb_whisper_asr *a) {
    if (!a) return;
    free(a->model_path);
    free(a->cli_path);
    free(a->pcm_buf);
    free(a->last_transcript);
    free(a);
}

int wb_whisper_asr_feed(wb_whisper_asr *a, const int16_t *pcm,
                        size_t nframes) {
    if (!a || !pcm || nframes == 0) return -1;
    size_t need = a->pcm_nframes + nframes;
    if (need > a->pcm_cap) {
        size_t nc = a->pcm_cap ? a->pcm_cap * 2 : 16384;
        while (nc < need) nc *= 2;
        int16_t *nb = realloc(a->pcm_buf, nc * sizeof(int16_t));
        if (!nb) return -1;
        a->pcm_buf = nb; a->pcm_cap = nc;
    }
    memcpy(a->pcm_buf + a->pcm_nframes, pcm, nframes * sizeof(int16_t));
    a->pcm_nframes += nframes;
    return 0;
}

char *wb_whisper_asr_transcribe(wb_whisper_asr *a) {
    if (!a || a->pcm_nframes == 0) return NULL;
    fprintf(stderr, "wb_whisper: transcribing %zu frames...\n", a->pcm_nframes);

    if (write_wav(WHISPER_TMP, a->pcm_buf, a->pcm_nframes, a->sample_rate) != 0)
        return strdup("[wav write failed]");

    FILE *vf = fopen(WHISPER_TMP, "rb");
    if (vf) {
        fseek(vf, 0, SEEK_END);
        fprintf(stderr, "wb_whisper: temp WAV = %ld bytes\n", ftell(vf));
        fclose(vf);
    }

    char *text = run_whisper(WHISPER_TMP, a->model_path, a->cli_path);

    free(a->pcm_buf);
    a->pcm_buf = NULL;
    a->pcm_nframes = 0;
    a->pcm_cap = 0;
    unlink(WHISPER_TMP);

    a->last_transcript = text;
    return text;
}

int wb_whisper_asr_reset(wb_whisper_asr *a) {
    if (!a) return -1;
    free(a->pcm_buf);
    a->pcm_buf = a->pcm_nframes = a->pcm_cap = 0;
    free(a->last_transcript);
    a->last_transcript = NULL;
    return 0;
}

const char *wb_whisper_asr_last(wb_whisper_asr *a) {
    return a ? a->last_transcript : NULL;
}
