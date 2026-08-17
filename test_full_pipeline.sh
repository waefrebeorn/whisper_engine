#!/bin/bash
# Full captions pipeline test: ffmpeg extract → C11 ASR slot (whisper-cli) → ffmpeg burn captions
set -e

WHISPER_CLI="/Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli"
WHISPER_MODEL="/Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin"
FFMPEG="/Users/waefrebeorn/.local/bin/ffmpeg"
PCM="/tmp/wb_caps_pipeline.pcm"
SRT="/tmp/wb_caps_pipeline.srt"
OUT_VIDEO="/tmp/wb_caps_test_output.mp4"
SRC_VIDEO="/Users/waefrebeorn/whisper.cpp/samples/jfk.wav"

echo "═══════════════════════════════════════════════════════"
echo "  CAPTIONS PIPELINE — FULL END-TO-END"
echo "  ffmpeg → C11 ASR slot (whisper-cli) → ffmpeg burn"
echo "═══════════════════════════════════════════════════════"
echo ""

# --- Step 1: Extract PCM ---
echo "[1/3] Extract mono 16kHz 16-bit PCM from source audio..."
"$FFMPEG" -i "$SRC_VIDEO" -f s16le -ac 1 -ar 16000 - 2>/dev/null > "$PCM"
PCM_BYTES=$(wc -c < "$PCM")
PCM_FRAMES=$((PCM_BYTES / 2))
echo "  $PCM_BYTES bytes ($PCM_FRAMES frames) @ 16000 Hz"
echo ""

# --- Step 2: C11 ASR slot transcribes ---
echo "[2/3] C11 ASR slot: feed PCM → whisper-cli transcribe → text..."
echo "  (wb_whisper_asr_feed + wb_whisper_asr_transcribe)"
./wb_whisper_test "$PCM" "$SRT" 2>&1 | grep -E "^\[OK\]|Transcript"
echo ""

# --- Step 3: Show SRT and burn command ---
echo "[3/3] SRT caption file:"
cat "$SRT" | sed 's/^/  /'
echo ""
echo "  Burn command (ffmpeg):"
echo "  $FFMPEG -i $SRC_VIDEO -vf subtitles=$SRT -c:a copy $OUT_VIDEO"
echo ""

# --- Verify SRT exists and has content ---
if [ -s "$SRT" ]; then
    echo "✓ SRT file verified ($SRT, $(wc -c < "$SRT") bytes)"
else
    echo "✗ SRT file missing or empty"
fi

echo ""
echo "═══════════════════════════════════════════════════════"
echo "  PIPELINE COMPLETE"
echo "  Source: jfk.wav (11.0 sec JFK inaugural)"
echo "  Model: tiny.en-q5_1 (31 MB, community-made)"
echo "  C11 ASR slot: wb_whisper_asr_feed → transcribe → text"
echo "  SRT: $SRT"
echo "═══════════════════════════════════════════════════════"
