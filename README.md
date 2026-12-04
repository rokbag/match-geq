# MatchGEQ

MatchGEQ is a 31-band graphic equalizer and reference-matching audio effect. It listens to the track passing through the plug-in, compares its spectrum with up to five reference files, and suggests a curve you can apply and adjust with the EQ sliders.

![MatchGEQ with 31 EQ bands and a suggested correction ready to apply](docs/images/matchgeq.png)

## Match a reference

1. Insert MatchGEQ on the track you want to shape.
2. Drop one or more reference audio files onto **References** and click **Analyze**. WAV is a good starting format.
3. Click **Learn**, play a representative section of your track, then click **Stop**.
4. When the status reads **Ready to apply**, click **Apply Match**. Adjust the sliders to taste and use the plug-in's bypass to compare.

The input capture and each usable reference need at least 65,536 samples of non-silent audio. MatchGEQ shows a warning for skipped files and analyzes the remaining references. **Settings** lets you change how the matching engine combines stereo channels and centers the correction curve.

## Build from source

You need CMake 3.24 or newer, Ninja, Git, and a C++23 toolchain with the platform SDK. On Windows, run the commands from a Visual Studio Developer PowerShell with the C++ workload installed. On macOS, use the Xcode toolchain. CMake downloads JUCE 8.0.12, GoogleTest 1.17.0, and spdlog 1.17.0 on the first configure.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target MatchGEQ_VST3 MatchGEQ_Standalone
```

On macOS, build the Audio Unit with `cmake --build build --target MatchGEQ_AU`.

## Install the plug-in

Find the built bundles under `build/plugin/MatchGEQ/MatchGEQ_artefacts/Debug/`. VST3 is in the `VST3/` subdirectory and Audio Unit is in `AU/`. If you built a different configuration, use its name in place of `Debug`.

Close your DAW before replacing a previous build. Copy the entire bundle to the directory below, then rescan plug-ins in the DAW.

| Platform | Bundle | Installation directory |
| --- | --- | --- |
| Windows | `MatchGEQ.vst3` | `C:\Program Files\Common Files\VST3` |
| macOS | `MatchGEQ.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| macOS | `MatchGEQ.component` | `~/Library/Audio/Plug-Ins/Components/` |

On Windows, writing to the system VST3 directory requires administrator privileges.

### If macOS blocks the downloaded VST3

The macOS GitHub release uses an ad hoc signature and ships without Apple notarization. If macOS blocks a copy you downloaded from this repository's GitHub Releases, quit your DAW, copy the bundle to the VST3 directory above, and run these commands in Terminal.

```sh
plugin="$HOME/Library/Audio/Plug-Ins/VST3/MatchGEQ.vst3"
xattr -rd com.apple.quarantine "$plugin"
codesign --force --deep --sign - "$plugin"
```

Reopen your DAW and rescan plug-ins.

## Run the offline tests

```sh
cmake --build build --target MatchGEQ_processor_ut
ctest --test-dir build --output-on-failure -R "^PluginProcessorTest[.]"
```

Build the `ut` target to build and run the complete CTest suite. The processor tests exercise the plug-in outside a DAW.

## License

MatchGEQ is licensed under the GNU Affero General Public License, version 3 only (AGPL-3.0-only). See [LICENSE](LICENSE).

Dependencies retain their own licenses. This build uses the AGPLv3 option for [JUCE 8.0.12](https://github.com/juce-framework/JUCE/blob/8.0.12/LICENSE.md). [GoogleTest 1.17.0](https://github.com/google/googletest/blob/v1.17.0/LICENSE) uses the BSD 3-Clause License, and [spdlog 1.17.0](https://github.com/gabime/spdlog/blob/v1.17.0/LICENSE) uses the MIT License.
