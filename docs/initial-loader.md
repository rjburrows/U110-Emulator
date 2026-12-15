# Initial AU / VST3 / Standalone loader (0.0.7)

0.0.19 now runs [native U-110 only](native-only.md). The loader history below
predates native audio and the current patch bank.
Host audio/MIDI now work for that scoped instrument. Earlier checkpoints below are historical.

Current 0.0.14 update: the worker validates a six-second native empty-card idle
scan and retains its CPU/device machine at that snapshot. It does not yet clock
it from the host or pass through host MIDI/audio. The new CLI MIDI and offline
PCM experiments are separate; see [current evidence](stage1-card-sense-midi.md).
Earlier boundary descriptions below are historical.

Historical 0.0.7 loader checkpoint. Version 0.0.13 retains this architecture and
uses the later [PCM-input checkpoint](stage1-mute-input.md). See also the
[approved front panel](front-panel.md).

The shared JUCE processor/editor now produces macOS AU, VST3 and Standalone
bundles. Choose the folder containing the five supported U-110 ROMs. The worker
validates their exact sizes and SHA-256 values, assembles the internal wave map,
and runs the unchanged firmware to the current panel-input checkpoint. The UI
reports ROM readiness and failures. Reload repeats validation and the startup check.

This is a silent development loader. Audio and firmware MIDI are not implemented.
The processor advertises an instrument with stereo output, no audio input and
MIDI input, then clears the audio and MIDI buffers. No MIDI is echoed. The existing
engine still stops at PC 0x4118 reading switch-scan address 0x1300, after 42,856,833
oscillator periods. The startup banner has been cleared by firmware at that point.
The loader does not synthesize a ready/patch screen or advance the engine further.

## Lifecycle and state

Each processor owns one worker and its own validated firmware/wave bytes. The
worker alone loads files, runs the bounded firmware probe and retains ROM data.
The audio callback takes no session mutex and does no file access, loading,
allocation or emulation. The editor polls copied status snapshots on the message
thread. Closing/reopening it preserves the processor's loaded session.

There is one pending request slot; the latest request supersedes earlier queued
work. An obsolete in-flight result cannot replace a newer request. Destruction
joins the worker after its current bounded startup check. File I/O still depends
on the operating system; there is no fixed wall-time guarantee for storage access.
A failed replacement leaves the previous validated session and good saved folder
intact. If there has never been a successful load, a failed folder remains available
for relocation/retry. Unloading/restoring an empty folder clears the session.

Versioned host state saves only the selected folder reference. It contains no ROM
bytes, battery RAM, patch data, live CPU state or audio. Restoring requests a fresh
validation/startup check asynchronously. Missing/moved ROMs produce an error and
can be relocated with the folder chooser. Invalid/oversized/unsupported state is
rejected without changing the folder. State input is bounded to 64 KiB and paths
to 4096 bytes. A restore accepted while busy is preserved in a subsequent save.
Standalone uses JUCE's normal application-state persistence around this same codec;
restoration is tested at processor level, not by a full application relaunch.

## Build

Core/worker tests remain independent of JUCE and Roland files:

```sh
cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core -j4
ctest --test-dir build/core --output-on-failure
```

The integration requires a local, complete JUCE **8.0.15** checkout. No dependency
is downloaded automatically. See the [macOS build instructions](../README.md#build-au-vst3-and-standalone-on-macos)
for the pinned revision and checkout commands.

```sh
cmake -S . -B build/plugin -DCMAKE_BUILD_TYPE=Release \
  -DU110_BUILD_PLUGIN=ON -DU110_JUCE_SOURCE_DIR=/absolute/path/to/JUCE-8.0.15 \
  -DU110_PLUGIN_OUTPUT_DIR=/private/tmp/u110-products
cmake --build build/plugin -j4
ctest --test-dir build/plugin --output-on-failure
```

With that staging option, bundles are under `/private/tmp/u110-products/Release/`.
Without it, artifacts are under `build/plugin/plugin/U110Emulator_artefacts/Release/`.
Use an unsynced staging directory: the local File Provider added duplicate numbered
resource files/metadata inside workspace bundles after signing, invalidating them.
Staging clean bundles outside that folder resolved VST3 loading. The release ZIP
is assembled directly from this clean staging area.
The host displays **MIDI Vintage** as the manufacturer of **U-110 Emulator**.
The AU identity remains `aumu / Uone / Rmid` for existing projects. The bundle
ID is `org.midivintage.u110emulator`.
The build seals completed bundles with local ad-hoc signatures. It removes
extended Finder/resource metadata from generated bundles before signing; original
sources and dependencies are untouched. Bundles are not installed automatically.
The current [macOS preview](installation.md) targets macOS 11 or later with universal arm64 and x86_64 binaries.

For manual host installation, copy the `.component` to
`~/Library/Audio/Plug-Ins/Components/` and the `.vst3` to
`~/Library/Audio/Plug-Ins/VST3/`. The `.app` can be opened directly. Use the folder
chooser to select your existing external ROM directory. No ROMs are included.

## Verification and remaining acceptance

The Release integration runs nine CTest suites. Seven engine/worker suites also
pass with ASan/UBSan; those sanitizer runs do not cover JUCE or the format wrappers.
The standalone worker and actual processor are additionally exercised with the
private ROMs. Tests cover missing/wrong-size/corrupt dumps, concurrent instances,
latest-request behavior, safe destruction, callback silence at three sample rates
and four block sizes, malformed state, host-reference restoration, failed
replacement and editor creation/painting/reopening. The editor preview is an actual
render after private-ROM validation, not a mockup.

The bundle test loads the real VST3 through JUCE's host scanner and checks identity,
instantiation, processing, state and editor creation. It also loads the actual AU
factory and calls its direct interface: Open with a null host instance, method
selector lookup, initialization and stereo rendering. System AudioComponent
registration was unavailable in this runtime, so this direct ABI check does not
establish AU registrar/host acceptance. It installs/registers nothing. All three
assembled bundles undergo strict signature checks after copying into the release.

These checks do not establish Logic/Bitwig plug-in-manager scanning or a DAW project
save/reopen round trip. Those host checks remain to perform after installation.
Standalone native-window/device startup and full app relaunch are also unverified.
The firmware's prior checkpoints, pinned CPU sources and original D20 tree remain
unchanged. Evidence is recorded in `references/verification.json` and loader logs.

Next verify installation/scanning and folder restoration in the intended hosts.
Engine development then resumes with switch scanning and native button input;
normal boot, MIDI and PCM audio remain separate milestones.
