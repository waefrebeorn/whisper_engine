/* wb_whisper.c — C11 ASR slot wrapper around whisper-cli.
 *
 * Implements the distiller-c11 ai.c/ai.h ASR pattern:
 *   asr_create / asr_feed / asr_transcribe / asr_free
 *
 * The recognizer callback shells out to whisper-cli to transcribe
 * a temp WAV file. Caller frees the returned string.
 */

#include "wb_whisper.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

struct wb_whisper_asr {
    char *model_path;
    char *cli_path;
    uint32_t sample_rate;
    int16_t *pcm_buf;
    size_t pcm_nframes;
    size_t pcm_cap;
    char *last_transcript;
};

/* Write mono 16-bit PCM as WAV. Returns 0 on success. */
static int write_wav(const char *path, const int16_t *pcm, size_t nframes, int sr) {
    if (!pcm || nframes == 0) return -1;

    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "wb_whisper: fopen %s: %s\n", path, strerror(errno));
        return -1;
    }

    /* RIFF header */
    fwrite("RIFF", 1, 4, f);
    uint32_t chunk_size = 36 + (uint32_t)nframes * 2;
    fwrite(&chunk_size, 4, 1, f);
    fwrite("WAVE", 1, 4, f);

    /* fmt chunk */
    fwrite("fmt ", 1, 4, f);
    uint32_t fmt_size = 16;
    fwrite(&fmt_size, 4, 1, f);
    uint16_t audio_fmt = 1;       /* PCM */
    uint16_t channels = 1;
    uint32_t sample_rate = (uint32_t)sr;
    uint32_t byte_rate = sample_rate * 2;
    uint16_t block_align = 2;
    uint16_t bits_per_sample = 16;

    fwrite(&audio_fmt, 2, 1, f);
    fwrite(&channels, 2, 1, f);
    fwrite(&sample_rate, 4, 1, f);
    fwrite(&byte_rate, 4, 1, f);
    fwrite(&block_align, 2, 1, f);
    fwrite(&bits_per_sample, 2, 1, f);

    /* data chunk */
    fwrite("data", 1, 4, f);
    uint32_t data_size = (uint32_t)nframes * 2;
    fwrite(&data_size, 4, 1, f);
    size_t written = fwrite(pcm, 2, nframes, f);
    if (written != nframes) {
        fclose(f);
        return -1;
    }

    fclose(f);
    return 0;
}

/* Run whisper-cli on a WAV file and return the transcript text (malloc'd).
 * The .txt output goes to /tmp/wb_whisper_out.txt; we read it and clean up.
 * NOTE: whisper-cli requires -otxt -osrt flags to produce output files on
 * some versions. Without them, only stdout text is produced. */
static char *run_whisper(const char *wav_path, const char *model_path,
                         const char *cli_path) {
    /* Build command with explicit output flags for reliability.
     * -nt = no timestamps (cleaner text). -of = output prefix. */
    char cmd[2048];
    int n = snprintf(cmd, sizeof(cmd),
             "\"%s\" -m \"%s\" -f \"%s\" -t 4 -nt -otxt -osrt -of /tmp/wb_whisper_out > /dev/null 2>&1",
             cli_path, model_path, wav_path);
    if (n < 0 || (size_t)n >= sizeof(cmd)) {
        return strdup("[command too long]");
    }

    int ret = system(cmd);
    if (ret != 0) {
        return strdup("[whisper-cli failed]");
    }

    /* Read the .txt output */
    FILE *f = fopen("/tmp/wb_whisper_out.txt", "r");
    if (!f) {
        return strdup("[whisper output not found]");
    }

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);

    if (len <= 0) {
        fclose(f);
        return strdup("[whisper returned empty]");
    }

    char *text = malloc((size_t)len + 1);
    if (!text) {
        fclose(f);
        return strdup("[malloc failed]");
    }

    size_t nread = fread(text, 1, (size_t)len, f);
    text[nread] = '\0';
    fclose(f);

    /* Trim trailing whitespace */
    while (nread > 0 && (text[nread-1] == '\n' || text[nread-1] == '\r' || text[nread-1] == ' '))
        text[--nread] = '\0';

    /* Clean up all temp output files */
    unlink("/tmp/wb_whisper_out.txt");
    unlink("/tmp/wb_whisper_out.vtt");
    unlink("/tmp/wb_whisper_out.srt");
    unlink("/tmp/wb_whisper_out.lrc");
    unlink("/tmp/wb_whisper_out.csv");
    unlink("/tmp/wb_whisper_out.json");
    unlink("/tmp/wb_whisper_out.json.full");
    unlink("/tmp/wb_whisper_out.words");
    unlink("/tmp/wb_whisper_out.ass");

    return text;
}

/* --- ASR API implementation (distiller-c11 pattern) --- */

wb_whisper_asr *wb_whisper_asr_create(const char *model_path,
                                       const char *cli_path,
                                       uint32_t sample_rate) {
    if (!model_path || !cli_path || sample_rate == 0) return NULL;

    wb_whisper_asr *a = calloc(1, sizeof(*a));
    if (!a) return NULL;

    a->model_path = strdup(model_path);
    a->cli_path = strdup(cli_path);
    a->sample_rate = sample_rate;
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
        size_t ncap = a->pcm_cap ? a->pcm_cap * 2 : 16384;
        while (ncap < need) ncap *= 2;
        int16_t *nb = realloc(a->pcm_buf, ncap * sizeof(int16_t));
        if (!nb) return -1;
        a->pcm_buf = nb;
        a->pcm_cap = ncap;
    }
    memcpy(a->pcm_buf + a->pcm_nframes, pcm, nframes * sizeof(int16_t));
    a->pcm_nframes += nframes;
    return 0;
}

char *wb_whisper_asr_transcribe(wb_whisper_asr *a) {
    if (!a || a->pcm_nframes == 0) return NULL;

    /* Write temp WAV */
    if (write_wav(WHISPER_TMP, a->pcm_buf, a->pcm_nframes, a->sample_rate) != 0) {
        return strdup("[wav write failed]");
    }

    /* Run whisper-cli */
    char *text = run_whisper(WHISPER_TMP, a->model_path, a->cli_path);

    /* Clean up PCM buffer */
    free(a->pcm_buf);
    a->pcm_buf = NULL;
    a->pcm_nframes = 0;
    a->pcm_cap = 0;

    /* Clean up temp WAV */
    unlink(WHISPER_TMP);

    a->last_transcript = text;
    return text;
}

int wb_whisper_asr_reset(wb_whisper_asr *a) {
    if (!a) return -1;
    free(a->pcm_buf);
    a->pcm_buf = NULL;
    a->pcm_nframes = 0;
    a->pcm_cap = 0;
    free(a->last_transcript);
    a->last_transcript = NULL;
    return 0;
}

const char *wb_whisper_asr_last(wb_whisper_asr *a) {
    return a ? a->last_transcript : NULL;
}
