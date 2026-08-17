#!/bin/bash
# Quick verification: run whisper-cli directly (not through C wrapper)
# to confirm it works from the shell.

WHISPER_CLI="/Users/waefrebeorn/whisper.cpp/build/bin/whisper-cli"
WHISPER_MODEL="/Users/waefrebeorn/whisper.cpp/models/ggml-tiny.en-q5_1.bin"
JFK="/Users/waefrebeorn/whisper.cpp/samples/jfk.wav"
OUTDIR="/tmp/wb_verify_$(date +%s)"

mkdir -p "$OUTDIR"

echo "=== Direct whisper-cli test (shell, not C) ==="
echo "Model: $WHISPER_MODEL"
echo "Audio: $JFK"
echo "Output dir: $OUTDIR"
echo ""

"$WHISPER_CLI" -m "$WHISPER_MODEL" -f "$JFK" -t 4 -nt -otxt -osrt -of "$OUTDIR/jfk" 2>&1 | grep -E "total time|system_info"

echo ""
echo "=== Transcript (.txt) ==="
cat "$OUTDIR/jfk.txt" 2>/dev/null
echo ""
echo "=== SRT (.srt) ==="
cat "$OUTDIR/jfk.srt" 2>/dev/null

echo ""
echo "=== Files produced ==="
ls -la "$OUTDIR"/*.txt "$OUTDIR"/*.srt 2>/dev/null

# Clean up
rm -rf "$OUTDIR"
