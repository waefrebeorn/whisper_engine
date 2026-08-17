/* wb_whisper.h — C11 ASR slot API (whisper-cli backend).
 *
 * Implements the distiller-c11 ai.c/ai.h ASR pattern:
 *   opaque asr struct, feed PCM, transcribe, free.
 * The recognizer shells out to whisper-cli.
 */

#ifndef WB_WHISPER_H
#define WB_WHISPER_H

#include <stdint.h>
#include <stddef.h>

/* Default paths — override at compile time with -DWHISPER_CLI=... etc. */
#ifndef WHISPER_CLI
#define WHISPER_CLI  "/Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli"
#endif
#ifndef WHISPER_MODEL
#define WHISPER_MODEL "/Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin"
#endif
#ifndef WHISPER_SR
#define WHISPER_SR 16000
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct wb_whisper_asr wb_whisper_asr;

/* Create an ASR slot. Returns NULL on error. */
wb_whisper_asr *wb_whisper_asr_create(const char *model_path,
                                       const char *cli_path,
                                       uint32_t sample_rate);

/* Free the ASR slot. */
void wb_whisper_asr_free(wb_whisper_asr *a);

/* Feed mono 16-bit PCM frames into the ASR slot. Returns 0 on success. */
int wb_whisper_asr_feed(wb_whisper_asr *a, const int16_t *pcm,
                        size_t nframes);

/* Transcribe all fed PCM by shelling out to whisper-cli.
 * Returns malloc'd transcript text (caller frees), or NULL on error/empty.
 * Resets the PCM buffer after transcription. */
char *wb_whisper_asr_transcribe(wb_whisper_asr *a);

/* Reset the PCM buffer without transcribing (discard fed audio). */
int wb_whisper_asr_reset(wb_whisper_asr *a);

/* Get pointer to last transcript (static, valid until next transcribe/reset).
 * Do NOT free this pointer. */
const char *wb_whisper_asr_last(wb_whisper_asr *a);

#ifdef __cplusplus
}
#endif

#endif /* WB_WHISPER_H */
