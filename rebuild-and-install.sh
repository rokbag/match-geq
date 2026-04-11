#!/bin/bash
set -e

# Quick rebuild and install script for MatchGEQ

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"

echo "🔨 Building MatchGEQ VST3..."
cd "$BUILD_DIR"
ninja MatchGEQ_VST3 MatchGEQ_AU

echo
echo "📦 Installing plugins..."
"$SCRIPT_DIR/install-plugin.sh"
