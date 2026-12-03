# Install MatchGEQ

Follow the [build instructions](README.md#build-from-source) first. With the documented Debug build, the plug-in bundles are in these folders:

- VST3 bundle in `build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/VST3/`
- Audio Unit bundle in `build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/AU/` after building `MatchGEQ_AU` on macOS

Close your DAW before replacing a previous build. Copy the entire bundle to the plug-in directory, then rescan plug-ins in the DAW.

| Platform | Bundle | Installation directory |
| --- | --- | --- |
| Windows | `MatchGEQ.vst3` | `C:\Program Files\Common Files\VST3` |
| macOS | `MatchGEQ.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| macOS | `MatchGEQ.component` | `~/Library/Audio/Plug-Ins/Components/` |

On Windows, writing to the system VST3 directory requires administrator privileges.

For a different build configuration, replace `Debug` with that configuration in the artifact path and copy the bundle manually.
