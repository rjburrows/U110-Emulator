# Startup default

## Set up a starting bank

1. Open **U-110 Emulator** standalone. In **Config**, choose your ROM folder and firmware. Wait for **U110 Ready**.
2. In **SysEx**, select **Load .syx** and choose your own U-110 factory bank. Follow the [native transfer instructions](midi-and-sysex.md#native-sysex) and wait for the complete transfer. Verify the received sounds before saving.
3. Set MIDI channels, parts, voice reservations and other sound parameters with the firmware. Write edits you intend to store. Insert any required PCM cards in the four slots.
4. Select the starting patch and set the volume.
5. In **Config > Startup default**, click **Save Current State as Default**. Confirm if replacing a saved copy. The mode changes to **User Default State**. Check the firmware and local save time below it.
6. New AU and VST3 instances use that revision's saved sound. Either plug-in can also save a default. Existing tracks, open instances and saved projects retain their own sounds.
7. Choose **Initialised Memory (Ac.Piano)** to start future instances with firmware-initialized RAM while retaining the saved copy. **Cold boot** initializes the current instance immediately and discards unsaved edits. An initialised bank can differ from the factory SysEx bank.

**Restore User Default** asks before replacing this instance's memory, gain and card assignments. It works even when automatic loading is off. **Clear Default** deletes only the current revision's saved copy after confirmation. Changing the mode or clearing the copy leaves the running sound unchanged. A damaged copy can be replaced or cleared.

## Startup priority

| Operation | Result |
|---|---|
| New AU or VST3 | Enabled default for this revision, otherwise initialized memory |
| DAW project, preset or duplicate track | Host state takes priority |
| Standalone launch | Last session when available unless **Use startup default** is selected |
| Explicit Standalone load | Selected state file |
| Warm boot | Current sound memory |
| Cold boot | Initialized memory. Back up unsaved edits first. |

Standalone starts with **On launch: Resume previous session**. The last session takes priority when available. Choose **On launch: Use startup default** to skip automatic recall. Normal session saving and explicit file loading still work. The launch setting has no effect in a DAW.

A DAW project, preset or duplicated track takes priority over startup, even during loading. If project ROMs are unavailable, select the correct folder in Config to retry with the saved project data. Plug-ins have no standalone session file menu.

The status bar ends in **Initialised Memory**, **Loaded User Default** or **Loaded Previous state**. Standalone recall includes the save time or selected filename. Invalid defaults produce a warning and firmware initialization. An unavailable PCM image leaves its reference intact. Use **Insert PCM card** to locate the original image again.

## Backing up your settings

- macOS — `~/Library/Application Support/MIDI Vintage/U-110 Emulator/`
- Windows — `%APPDATA%\MIDI Vintage\U-110 Emulator`

Quit the app and host before copying the settings folder, including **Defaults**. These paths hold the ROM preference and user defaults. Use **Options → Save current state** for a portable copy of your Standalone session. Separately back up projects, [Standalone state files](standalone.md#save-a-session-or-bank), ROMs and card images. To migrate, keep a copy of the destination settings, restore the defaults for the same firmware, then select the ROM folder on the new machine. Reinsert missing card images in their original slots and check a copy of the project before saving.

![Config showing ROM selection, card slots and startup default](images/u110-config.png)

The Defaults subfolder contains `U110-2.00.defaultstate` and/or `U110-2.03.defaultstate`. The separate `start-with-default` marker controls standalone launch. These files are local user data.

The saved default includes sound memory, selected patch, volume and card file references. Keep the original ROM and card files separately. The ROM folder is a separate **Config** preference. Reselect direct MIDI ports after reopening a project.

## Recovery and shared defaults

Each load uses one snapshot. Saving or clearing a default in another instance leaves the running sound alone. If the stored copy changes while a confirmation is open, review the refreshed details and try again.

If Standalone cannot resume, it keeps the previous settings entry for recovery. See [opening older projects](state-compatibility.md).

If a project cannot be restored, the plug-in preserves its original sound data for subsequent saves. Correct the ROM configuration and reload the project. To abandon recovery, choose **Config → Discard Unresolved State** and confirm. Subsequent saves then use the current instrument state.

[User guide](user-guide.md) · [Troubleshooting](troubleshooting.md) · [Test procedures](release-readiness.md)
