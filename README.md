# U-110 Emulator

MIDI Vintage · Independent emulator for the Roland U-110 · [AGPL-3.0](LICENSE)

Supply your own firmware and wave ROMs. Keep ROM images, PCM cards and patch dumps outside this repository.

0.0.37 is a manual-copy dry-audio candidate for AU, VST3 and Standalone.
It includes direct and host SysEx, native file replay and capture, the idle
transfer clock, and Config zoom. The service probe covers the original test
program. See [SysEx and zoom](docs/d20-menus-native-sysex.md) and the
[system validation matrix](docs/service-test-investigation.md#system-validation-against-the-january-1989-service-notes).

### AI Coding Assist Note:
This code was produced by myself co-engineering with AI tools (specifically Codex).
However, this is **not** a 'vibe-coded' application. I have a technical background as both a
programmer an technical system builder.  As much as possible I have tried to ensure CPU/RAM efficiency,
robust code deployment and secure and reliable operations.  I did not write every line of code
by hand myself, but I have taken every care possible in its build and operational testing.
That said - nothing is perfect. So as you find issues - please log issues with the error and steps to reproduce.

## First sound

Open Config in Standalone or the plug-in and choose the folder containing your U-110 firmware and four internal wave ROMs. Wait for the ready display. Select a patch with Inc/Dec and press Audition, or send a note on a receive channel assigned to a part in that patch.

## Current features and limits

The original firmware drives the panel and six-part PCM playback. AU and VST3 expose a stereo Mix and six optional independent outputs for the 35 dry output modes. Each carries one mono signal. The AU also accepts Logic Pro's **Multi-Output (7xStereo)** layout and duplicates each auxiliary signal across its pair. The 15 effect-enabled modes play through Mix only. Audible chorus/tremolo and physical jack behavior remain open. See [host output routing](docs/host-multi-output.md).

Use **SysEx** in AU, VST3 or Standalone to select virtual or physical MIDI
ports, replay a `.syx` file into the live firmware, or save complete frames
from a native dump. The host MIDI route also carries SysEx in both directions
when the host supports it. Enable Exclusive and match the firmware device ID.
Check Memory Protect before a bulk receive. Use one route per destination.
For recorded SysEx in Logic Pro, send from an External MIDI track over IAC to
the AU's **SysEx MIDI In**. See [Logic Pro SysEx routing](docs/d20-menus-native-sysex.md#sending-sysex-to-the-logic-pro-software-instrument).
**Config > Zoom** scales the whole editor from 75% to 250%.
See [native SysEx setup and limits](docs/d20-menus-native-sysex.md).

All six panel buttons operate the original firmware, with live LCD/LED updates,
64 internal patches, six-part factory multis, patch editing/writing and saved
patch memory. Inc/Dec selects patches; MIDI Program Change on the factory control
channel 16 selects patches 1–64. See [panel instructions](docs/panel-patches.md).

Right-click a front-panel PCM slot to insert or remove a card, or select its
row under **Config > PCM cards**. Choose a recognized `.bin` or `.rom` image.
The regular firmware Tone Media and Tone Number controls select the sound
for each part. The DAW project or standalone last session remembers the four
slot assignments. See [PCM card setup](docs/pcm-card-inventory.md).

Older schemas 1–4 remain loadable and migrate to native playback. Existing folder,
master trim and valid patch RAM are retained. Old MVP projects now follow native
patch receive channels and envelopes; they will not reproduce the simplified
MVP's all-channel piano behavior. See [native-only migration](docs/native-only.md).

## Documentation

Use the [documentation guide](docs/README.md) for setup, architecture and validation. The [development history](docs/release-history.md) traces earlier versions, and the [boot probe guide](docs/boot-probe.md) covers private-ROM diagnostics.

## ROM selection

One U-110 program ROM and four internal wave ROMs are required. Config scans
only the selected folder. It accepts pinned U-110 firmware 2.03
(`roland_u110_pgm_(15179960).bin`) and 2.00 (`U110v200.BIN`). A single version
is shown as text. With both versions present, Config offers a selector,
defaults to 2.03, and saves the selected version in the project.
Identical firmware aliases count once. Each candidate is bounded to 512 KiB
and checked by size and SHA-256.
Names may change; contents establish identity. A file using an expected filename
with wrong contents fails immediately. Duplicate wave images and missing required images fail clearly. U-220 firmware is not substituted for U-110 firmware. The directory
scan is nonrecursive, considers `.bin`/`.rom` case-insensitively, and is limited to
128 candidates. Oversized candidates are rejected. Other valid-sized unmatched
images, including the supplied U-220 firmware/card files, do not satisfy a role.

A ROM folder selected and validated in **Config** becomes the default for new
AU, VST3, and standalone instances on this Mac. A fresh DAW instance cold-boots
with factory patch RAM. Opening a saved DAW project recalls that project's
folder, firmware, volume and patch RAM. The shared default stores the folder
path only.

The standalone app saves its current firmware selection, patch RAM, volume and
ROM folder on normal quit. After a successful restore, the status bar shows
**U110 Ready | Firmware and sound ROMs Running | Loaded Previous state from**
followed by the local save time. An explicit standalone state-file load shows
its filename. An undated DAW state ends with **Loaded Previous state**.
A fresh instance or a successful Cold or Warm boot shows the first two fields.

Internal waves are placed at `0x000000`, `0x100000`, `0x200000`, and `0x300000`
in a 4 MiB address space. The intervening card windows have placeholder bytes only;
they do not model absent cards. The Stage 0 CPU cannot yet access the PCM device.

Keep ROMs and manuals external to this repository.

## Build and test

Requires a C++17 compiler, CMake 3.22+, and Python 3 for tests and provenance checks.
The command-line file writer uses C11 exclusive-create mode, tested on macOS.
Core/worker builds use only the compiler and Python standard libraries. The
optional GUI/plug-in build also requires the pinned local JUCE checkout.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
ctest --test-dir build --output-on-failure
```

The public tests use synthetic data and require no Roland files. Optional sanitizer
build: add `-DU110_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug` in a separate build directory.

### Build AU, VST3 and standalone on macOS

With the Xcode command-line tools and the prerequisites above installed, run
these commands from the repository root. Use a new dependency folder or point
CMake at an existing checkout of the same commit.

~~~sh
git clone https://github.com/juce-framework/JUCE.git local/JUCE
git -C local/JUCE checkout --detach 91ad83ae34a81e0833b1a2b0866f54846370ae53
cmake -S . -B build-mac -DCMAKE_BUILD_TYPE=Release \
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
to copy the signed AU, VST3 and Standalone after every full build. The target
updates the current user's plug-in folders and `~/Applications`, and stores
replaced bundles under `u110-local-backups` in the build directory. The option
defaults to OFF for fresh build directories.

## Provenance and next checkpoint

The CPU and its notices were copied byte-for-byte from the current D-20 working
tree, including the existing timer/ADC changes. The baseline includes uncommitted
D-20 0.1.36 work over commit `fffdc99`; its archive is retained separately. No D-20 source was changed.

`references/d20-baseline.json` pins all 284 captured D-20 source files, the archive
hash, and the seven imported CPU/reference files. `tools/verify_pins.py` checks
the imported files and generated catalog/opcode guard without the original tree.

The original imports remain unchanged. The U-110 build compiles a generated
CPU derivative with an explicit ADC timing correction: 88 state times become
264 oscillator periods. Its patch and both hashes are recorded separately.
It also compiles a separately pinned opcode derivative correcting indexed MULUB's
discarded memory operand, and a no-progress return guard for stalled dispatches.
See `references/mcs96-indexed-multiply.json` and
`references/mcs96-no-progress-return.json`.

See [initial loader checkpoint](docs/initial-loader.md),
[current engine analog-input checkpoint](docs/stage1-analog.md),
[historical LCD checkpoint](docs/stage1-lcd.md),
[historical PCM initialization checkpoint](docs/stage1-pcm-initialization.md),
[historical banked-memory checkpoint](docs/stage1-banked-memory.md),
[historical first Stage 1 checkpoint](docs/stage1-boot-bus.md),
[historical Stage 0 evidence](docs/stage0.md),
[hardware evidence](docs/hardware-evidence.md), and
[third-party provenance](THIRD_PARTY.md).

This independent project is not affiliated with Roland. The project license is
AGPL-3.0; retained third-party notices accompany their sources.
