# Plugin Installation Scripts

The plugin has been built and installed. Use these scripts to manage the VST3/AU plugins:

## Scripts

### 1. `./install-plugin.sh`
Copies pre-built plugins from `build/` to system plugin directories.
- **VST3**: `~/Library/Audio/Plug-Ins/VST3/MatchGEQ.vst3`
- **AU**: `~/Library/Audio/Plug-Ins/Components/MatchGEQ.component`

```bash
./install-plugin.sh
```

### 2. `./rebuild-and-install.sh`
Rebuilds the plugins AND installs them. Use this after code changes.

```bash
./rebuild-and-install.sh
```

### 3. `./copy-vst3.sh`
Quick one-liner to just copy VST3 (no build). Useful if only the plugin changed.

```bash
./copy-vst3.sh
```

## Manual Copy Commands

If you prefer direct commands:

```bash
# Copy VST3
cp -r build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/VST3/MatchGEQ.vst3 \
  ~/Library/Audio/Plug-Ins/VST3/

# Copy AU
cp -r build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/AU/MatchGEQ.component \
  ~/Library/Audio/Plug-Ins/Components/
```

## After Installing

1. **Rescan** your DAW's plugin directories (Ableton, Logic, etc.)
2. MatchGEQ should appear in your VST3/AU list

## Status

✅ Plugin built and installed to:
- VST3: `~/Library/Audio/Plug-Ins/VST3/MatchGEQ.vst3`
- AU: `~/Library/Audio/Plug-Ins/Components/MatchGEQ.component`
