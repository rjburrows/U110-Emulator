# Roland U-110 emulator

![U-110 Emulator front panel showing P-01 Ac.Piano on MIDI channel 1 and four empty PCM card slots](docs/images/u110-panel.png)

An independent, firmware-driven Roland U-110 emulator. **Version 0.0.38 is an experimental test build.** The original firmware runs the front panel, patch editor and MIDI processing. You can play six parts, edit and store 64 internal patches, and use up to four PCM cards.

This preview is for personal exploration and demonstration. Roland Corporation has no affiliation with this project and has neither endorsed nor sponsored it. Credit for the original instrument, firmware, sounds, branding and documentation belongs to Roland Corporation and the respective rights holders.

**Bring your own authorized ROM dumps.** The project supplies and downloads no Roland ROMs, PCM card images, factory banks or original manuals. See [copyright and licenses](docs/licensing.md).

[User guide](docs/user-guide.md) · [Preview notes](docs/preview-notes.md) · [Troubleshooting](docs/troubleshooting.md) · [Documentation](docs/README.md)

See [unreleased changes](docs/release-history.md#unreleased) for features being tested ahead of the next preview. The download links point to the published build.

## Availability

| Platform | Standalone | AU | VST3 |
|---|---|---|---|
| macOS 11 or later, Apple Silicon or Intel | Yes | Yes | Yes |
| Windows x64 | Yes | — | Yes |

The universal Mac build includes both architectures. Logic Pro uses the Audio Unit (AU). The macOS installer is unsigned and the build is not notarized. Installation on Windows and operation on an Intel Mac still need testing. See [known limitations](docs/known-limitations.md).

### Downloads

Open the [U-110 Emulator 0.0.38 pre-release](https://github.com/rjburrows/U110-Emulator/releases/tag/v0.0.38) and expand **Assets**. Choose the universal `.pkg` for macOS or the x64 `-Setup.exe` for Windows. For manual installation, choose the ZIP for your platform. The automatic source archives contain code only.

Check the matching SHA-256 file before installing. Both installers are unsigned and the Mac build is not notarized. Back up projects and saved defaults before updating. [Installation, updates and removal](docs/installation.md) · [Preview notes](docs/preview-notes.md)

## First sound

1. Put one supported U-110 program ROM and all four internal wave ROMs in one folder. Check the [filenames and SHA-256 values](docs/installation.md#rom-selection). You can leave the PCM card slots empty.
2. Open the standalone app or insert the instrument in your DAW. In Logic Pro, choose **MIDI Vintage → U-110 Emulator → Stereo**. Open **Config** and select your ROM folder.
3. Wait for **U110 Ready**. With initialized memory, the display reads **P-01:Ac.Piano**. Press **Audition** or play a note on MIDI channel 1.
4. To start new instances with your own bank, choose **SysEx → Load .syx**. Wait for the transfer to finish, check the sound, then choose **Config → Save Current State as Default**. Existing projects keep their saved sounds.

Initialized memory can differ from a factory bank. Empty patch slots do not by themselves indicate missing ROMs. See [Standalone audio and MIDI](docs/standalone.md) and [saving your work](docs/standalone.md#save-a-session-or-bank).

## Playing and recording

Use **Config → Zoom** to scale the editor from 75% to 250%. See [panel shortcuts and Page Jump](docs/user-guide.md#using-the-front-panel).

- **Patches and parts.** Use **INC** and **DEC** to change patches. The factory control channel is 16. Each part plays on the receive channel assigned in the patch. [Panel controls](docs/panel-patches.md) · [Part editing](docs/part-editing-and-allocation.md)
- **Separate outputs.** In Logic Pro choose **Multi-Output (7xStereo)** for the stereo mix and six independent mono signals, each duplicated across a stereo pair. The 35 dry modes support separate outputs. The 15 effects modes use Mix only. Audible chorus and tremolo are still incomplete. [Output routing](docs/host-multi-output.md)
- **PCM cards.** Extract ZIPs first. All 19 supported libraries accept standard and reversed-page dumps. Right-click a slot or open **Config → PCM cards** to insert or remove a `.bin` or `.rom` image. Use the original **Tone Media** and **Tone Number** controls to select a sound. Keep the image files in place for project recall. [Card setup](docs/pcm-card-inventory.md)
- **Startup and recall.** Standalone normally resumes your last session. Choose **On launch: Use startup default** to start with the same bank as new plug-in instances. Each firmware revision has its own default. [Startup guide](docs/startup-defaults.md) · [Older projects](docs/native-only.md)

## Logic Pro and SysEx

For a recorded dump, send an External MIDI track to a dedicated IAC bus. In the U-110 AU, choose that bus under **SysEx → SysEx MIDI In**. Keep notes and controllers on the instrument track. While a direct input is selected, the AU ignores host SysEx to prevent duplicate transfers. Choose **None** to receive host SysEx again.

All three formats can use virtual or physical MIDI ports. Use **Save .syx** to save complete messages captured from a firmware dump. Before receiving a bank, enable Exclusive, match the device ID and check Memory Protect. [Logic Pro and native SysEx setup](docs/midi-and-sysex.md#sending-sysex-to-the-logic-pro-software-instrument)

For two-way editing, see the [Edisyn routing example](docs/midi-and-sysex.md#connecting-edisyn-or-another-patch-editor).

## Origins and thanks

The U-110 grew out of the [D-20 emulator](https://github.com/rjburrows/D20-Emulator) project. Thanks to the Di-111 and MAME contributors for the CPU emulator, Valley Bell for the PCM research, and The Usual Suspects and the Gearmulator contributors for the LP sound engine and sample interpolation code. The [source notes](docs/upstream.md) explain how their work is used here.

## AI Coding Assist Note

I developed this emulator with AI coding assistance from Codex. My background is in programming and building technical systems. I didn’t write every line by hand. I’ve focused on CPU and memory use, reliable operation and testing. If something goes wrong, please [report the problem](CONTRIBUTING.md) with the error message and the steps to reproduce it.

## Development

[Documentation](docs/README.md) · [Saved-state compatibility](docs/state-compatibility.md) · [Test results](docs/release-readiness.md) · [Build and test](#build-and-test) · [Installer workflow](docs/packaging.md) · [Development history](docs/release-history.md)

Please read [Contributing](CONTRIBUTING.md) and [Security](SECURITY.md) before submitting a report. Keep ROMs, sound banks, personal projects and saved memory private.

Project code is licensed under [GNU AGPLv3](LICENSE). Imported components retain their own [notices and licenses](docs/licensing.md).

## Build and test

<details>
<summary>Build from source and run the tests</summary>

Requires a C++17 compiler, CMake 3.22+, and Python 3 for plug-in preparation, tests and provenance checks.
The command-line file writer uses C11 exclusive-create mode, tested on macOS.
Core/worker builds use only the compiler and Python standard libraries. The
optional GUI/plug-in build also requires the pinned local JUCE checkout.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

The public tests use synthetic data and require no Roland files. For a sanitizer
build, add `-DU110_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug` in a separate build directory.

### Build AU, VST3 and standalone on macOS

With the Xcode command-line tools and the prerequisites above installed, run
these commands from the repository root. Use a new dependency folder or point
CMake at an existing checkout of the same commit.

~~~sh
git clone https://github.com/juce-framework/JUCE.git local/JUCE
git -C local/JUCE checkout --detach 91ad83ae34a81e0833b1a2b0866f54846370ae53
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64' \
  -DU110_BUILD_PLUGIN=ON -DU110_JUCE_SOURCE_DIR="$PWD/local/JUCE" \
  -DU110_PLUGIN_OUTPUT_DIR="$PWD/build-mac/products"
cmake --build build-mac -j4
ctest --test-dir build-mac --output-on-failure
~~~

Find the three bundles under **build-mac/products/Release**. CMake applies
the wrapper patches to a build-local copy. See [dependency notices](THIRD_PARTY.md).

Historical development notes mention private logs, traces and archived baselines.
These are excluded from the source repository. The public tests use synthetic inputs.

### Local macOS build copies

Configure a personal plug-in build with `-DU110_INSTALL_LOCAL_AFTER_BUILD=ON`
to copy the locally signed AU, VST3 and Standalone after every full build. The target
updates the current user's plug-in folders and `~/Applications`, and stores
replaced bundles under `u110-local-backups` in the build directory. The option
defaults to OFF for fresh build directories.

</details>

### Standalone application icon

The standalone app uses its model-specific front-panel icon in Finder and the macOS Dock, including when minimized. Dock display was verified manually on macOS.
