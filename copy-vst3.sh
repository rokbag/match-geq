#!/bin/bash
# Quick copy VST3 to system plugins (no build, just copy from build dir)

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC="${SCRIPT_DIR}/build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/VST3/MatchGEQ.vst3"
DST="$HOME/Library/Audio/Plug-Ins/VST3/MatchGEQ.vst3"

if [ ! -d "$SRC" ]; then
    echo "❌ Build not found. Run: ninja MatchGEQ_VST3"
    exit 1
fi

echo "📦 Copying VST3 to $DST..."
mkdir -p "$(dirname "$DST")"
rm -rf "$DST"
cp -r "$SRC" "$DST"
echo "✓ Done"
