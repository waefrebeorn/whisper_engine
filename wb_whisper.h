/* wb_whisper.h — C11 ASR slot (whisper.cpp backend).
 *
 * Implements the distiller-c11 ai.c/ai.h ASR pattern:
 *   asr_create / asr_feed / asr_transcribe / asr_free
 *
 * The recognizer callback shells out to whisper-cli to transcribe
 * a temp WAV file. Caller frees the returned string.
 *
 * Build: cc -std=c11 -O2 -Wall -o wb_whisper_test wb_whisper_test.c wb_whisper.c -lm
 */

#ifndef WB_WHISPER_H
#define WB_WHISPER_H

#include <stdint.h>
#include <stddef.h>

/* Paths — can be overridden at compile time with -DWHISPER_CLI=... etc. */
#ifndef WHISPER_CLI
#define WHISPER_CLI  "/Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli"
#endif
#ifndef WHISPER_MODEL
#define WHISPER_MODEL "/Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin"
#endif
#ifndef WHISPER_TMP
#define WHISPER_TMP  "/tmp/wb_whisper_tmp.wav"
#endif
#ifndef WHISPER_SR
#define WHISPER_SR 16000
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct wb_whisper_asr wb_whisper_asr;

/* Create an ASR slot. model_path = path to ggml model bin,
 * cli_path = path to whisper-cli binary, sample_rate = expected PCM rate. */
wb_whisper_asr *wb_whisper_asr_create(const char *model_path,
                                       const char *cli_path,
                                       uint32_t sample_rate);

/* Free the ASR slot. */
void wb_whisper_asr_free(wb_whisper_asr *a);

/* Feed PCM frames (mono 16-bit) into the ASR slot. Returns 0 on success. */
int wb_whisper_asr_feed(wb_whisper_asr *a, const int16_t *pcm,
                        size_t nframes);

/* Transcribe all fed PCM. Returns malloc'd transcript text (caller frees),
 * or NULL if nothing fed / error. Resets the PCM buffer after transcription. */
char *wb_whisper_asr_transcribe(wb_whisper_asr *a);

/* Reset the PCM buffer without transcribing (discard fed audio). */
int wb_whisper_asr_reset(wb_whisper_asr *a);

/* Get the last transcript (static, valid until next transcribe/reset). */
const char *wb_whisper_asr_last(wb_whisper_asr *a);

#ifdef __cplusplus
}
#endif

#endif /* WB_WHISPER_H */
