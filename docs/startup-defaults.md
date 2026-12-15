# Startup default

## Set up a starting bank

1. Open **U-110 Emulator** standalone. In **Config**, choose your ROM folder and firmware. Wait for **U110 Ready**.
2. In **SysEx**, select **Load .syx** and choose your own U-110 factory bank. Follow the [native transfer instructions](d20-menus-native-sysex.md#native-sysex) and wait for the complete transfer. Verify the received sounds before saving.
3. Set MIDI channels, parts, voice reservations and other sound parameters with the firmware. Write edits you intend to store. Insert any required PCM cards in the four slots.
4. Select the starting patch and set the volume.
5. In **Config > Startup default**, click **Save Current State as Default**. Confirm if replacing a saved copy. The mode changes to **User Default State**. Check the firmware and local save time below it.
6. New AU and VST3 instances use that revision's saved sound. Either plug-in can also save a default. Existing tracks, open instances and saved projects retain their own sounds.
7. Choose **Initialised Memory (Ac.Piano)** to start future instances with firmware-initialised RAM while retaining the saved copy. **Cold boot** initialises the current instance immediately and discards unsaved edits. An initialised bank can differ from the factory SysEx bank.

**Restore User Default** asks before replacing this instance's memory, gain and card assignments. It works even when automatic loading is off. **Clear Default** deletes only the current revision's saved copy after confirmation. Changing the mode or clearing the copy leaves the running sound unchanged. A damaged copy can be replaced or cleared.

## Startup priority

Standalone starts with **On launch: Resume previous session**. The last session takes priority when available. Choose **On launch: Use startup default** to skip automatic recall. Normal session saving and explicit file loading still work. The launch setting has no effect in a DAW.

A DAW project, preset or duplicated track takes priority over startup, even during loading. If project ROMs are unavailable, select the correct folder in Config to retry with the saved project data. Plug-ins have no standalone session file menu.

The status bar ends in **Initialised Memory**, **Loaded User Default** or **Loaded Previous state**. Standalone recall includes the save time or selected filename. Invalid defaults produce a warning and firmware initialisation. An unavailable PCM image leaves its reference intact. Use **Insert PCM card** to locate the original image again.

## Storage and threading

The settings directory on macOS is `~/Library/Application Support/MIDI Vintage/U-110 Emulator`. The Defaults subfolder contains `U110-2.00.defaultstate` and/or `U110-2.03.defaultstate`. The separate `start-with-default` marker controls standalone launch. These files are local user data.

The snapshot uses the U-110 project codec for both battery-backed RAM chips, selected patch, gain, revision, time and four external PCM paths and SHA-256 fingerprints. It excludes ROM and card images, host routing, direct ports, notes, live audio buffers, button holds and editor preferences. Firmware restores persistent sound parameters from RAM. The ROM folder comes from the separate validated Config preference.

The loader worker validates a bounded snapshot after identifying the firmware, rechecks card images and prepares a native engine. Only the latest generation can publish. The existing audio handoff adopts gain with the engine. No default file reads, writes or locks run on the audio callback. Config reads metadata on opening or changing revisions. User writes use an instance-independent lock, a verified temporary file and atomic replacement. A SHA-256 digest covers the mode and entire encoded state.

## Recovery and shared defaults

Each load uses one snapshot. Saving or clearing a default in another instance leaves the running sound alone. If the stored copy changes while a confirmation is open, review the refreshed details and try again.

If a DAW project cannot be restored, the plug-in retains the original state for subsequent host saves. Panic and engine restarts do not discard it. Correct the ROM configuration and reload the project. To abandon recovery, choose **Config → Discard Unresolved State** and confirm. Subsequent saves then use the current instrument state.

## Regression checks

Run CTest for storage and worker race tests. Configure with `-DU110_TEST_ROM_DIR=/absolute/path/to/roms` to include the isolated native wrapper tests, or run `plugin/U110ShellTest --user-defaults /absolute/path/to/roms` from the build directory. An optional existing output directory as the final argument renders Config at all eight zoom levels. The tests create temporary preferences. Keep test ROMs, snapshots and previews outside source control.
