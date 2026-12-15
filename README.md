# U-110 Emulator

**MIDI Vintage · Version 0.0.37 · Experimental test build**

An independent, firmware-driven Roland U-110 emulator for personal exploration
and demonstration. The original firmware drives the panel, six parts, patch
editing and MIDI. The macOS preview provides universal Standalone,
Audio Unit (AU) and VST3 binaries for Apple Silicon and Intel Macs.

**No Roland ROMs, PCM card images, factory dumps or original manuals are supplied
or downloaded.** Supply one supported program ROM and four internal wave ROMs
you are authorised to use. Start with the [installation and ROM guide](docs/installation.md).

Roland Corporation and the respective rights holders retain their rights in the
original instrument, firmware, sounds, branding and documentation. This project
has no affiliation with, endorsement from or sponsorship by Roland Corporation.
See [copyright and licences](docs/licensing.md) and [AGPLv3](LICENSE).

[Known limitations](docs/known-limitations.md) · [Test results](docs/release-readiness.md) ·
[Report a bug](CONTRIBUTING.md) · [Security](SECURITY.md)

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
when the host supports it. In the AU, selecting a direct MIDI input gives it
exclusive control of incoming SysEx. Choose **None** to restore host SysEx input.
Host notes and controllers remain active. Enable Exclusive and match the firmware device ID.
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

## Startup default

A validated **Config** choice sets the shared ROM folder and firmware.
Choose **Save Current State as Default** to start new standalone, AU and
VST3 instances with your preferred bank, patch, gain and PCM card assignments.
Each firmware revision has a separate saved copy. **Initialised Memory (Ac.Piano)**
disables automatic loading without deleting it.

Standalone normally resumes the previous session on launch. Choose
**On launch: Use startup default** to skip automatic resume. Explicitly
opened files and DAW projects take priority. Changing the default leaves
existing projects and running instances unchanged.
See [Startup default and factory SysEx setup](docs/startup-defaults.md).

## Build and test

Requires a C++17 compiler, CMake 3.22+, and Python 3 for plug-in preparation, tests and provenance checks.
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
to copy the signed AU, VST3 and Standalone after every full build. The target
updates the current user's plug-in folders and `~/Applications`, and stores
replaced bundles under `u110-local-backups` in the build directory. The option
defaults to OFF for fresh build directories.

See [engineering history](docs/engineering-history.md) and [upstream sources](docs/upstream.md).

Maintainers can review the [manual packaging workflow](docs/packaging.md).
