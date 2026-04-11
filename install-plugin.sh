#!/bin/bash
set -e

# MatchGEQ Plugin Installation Script

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"

# Paths
VST3_BUILD="${BUILD_DIR}/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/VST3/MatchGEQ.vst3"
AU_BUILD="${BUILD_DIR}/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/AU/MatchGEQ.component"

VST3_INSTALL="${HOME}/Library/Audio/Plug-Ins/VST3"
AU_INSTALL="${HOME}/Library/Audio/Plug-Ins/Components"

# Colors for output
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${BLUE}=== MatchGEQ Plugin Installer ===${NC}"
echo

# Check if build directory exists
if [ ! -d "$BUILD_DIR" ]; then
    echo -e "${YELLOW}⚠ Build directory not found at: $BUILD_DIR${NC}"
    echo "Please build the plugin first with: ninja MatchGEQ_VST3"
    exit 1
fi

# Install VST3
if [ -d "$VST3_BUILD" ]; then
    echo -e "${BLUE}Installing VST3 plugin...${NC}"
    mkdir -p "$VST3_INSTALL"
    rm -rf "$VST3_INSTALL/MatchGEQ.vst3"
    cp -r "$VST3_BUILD" "$VST3_INSTALL/"
    echo -e "${GREEN}✓ VST3 installed to: $VST3_INSTALL/MatchGEQ.vst3${NC}"
else
    echo -e "${YELLOW}⚠ VST3 plugin not found at: $VST3_BUILD${NC}"
    echo "Build VST3 with: ninja MatchGEQ_VST3"
fi

echo

# Install AU (optional)
if [ -d "$AU_BUILD" ]; then
    echo -e "${BLUE}Installing AU plugin...${NC}"
    mkdir -p "$AU_INSTALL"
    rm -rf "$AU_INSTALL/MatchGEQ.component"
    cp -r "$AU_BUILD" "$AU_INSTALL/"
    echo -e "${GREEN}✓ AU installed to: $AU_INSTALL/MatchGEQ.component${NC}"
else
    echo -e "${YELLOW}⚠ AU plugin not found at: $AU_BUILD${NC}"
    echo "Build AU with: ninja MatchGEQ_AU"
fi

echo
echo -e "${GREEN}=== Installation Complete ===${NC}"
echo "The plugin should now be available in your DAW."
echo "Note: Some DAWs may need to rescan the plugin directories."
