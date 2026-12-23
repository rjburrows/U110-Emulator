# Playing the U-110 in Standalone

Open **U-110 Emulator** outside your DAW. If you are using AU or VST3, choose your keyboard, audio interface and buffer size in the host instead.

## Connect a keyboard and speakers

1. Open **Config → ROM folder** and choose the [required files](installation.md#rom-selection). Wait for **U110 Ready**.
2. Open **Options → Audio/MIDI Settings** from the macOS menu bar or the Windows app window. Choose the audio output device connected to your speakers or headphones. Enable the main stereo pair. Start at low volume.
3. Press **Audition**. If you hear the instrument, the audio path works.
4. Open **Audio/MIDI Settings** again and enable your keyboard under MIDI inputs. Play on channel 1 with the initialized piano, or match an active part’s receive channel. The **SysEx** port selectors are for sound data.
5. If a device disappears, reconnect it, reopen settings and select it again. Check [troubleshooting](troubleshooting.md) before resetting the instrument.

## Latency and dropouts

Try 256 samples first. For a faster response try 128 if playback stays clean. If you hear gaps, increase the buffer and test again with the same passage. In a DAW, try several parts inside one instance or freeze finished tracks. Performance depends on the host, sample rate, patch and computer.

## Save a session or bank

| Goal | Action | What to expect |
|---|---|---|
| Keep an edit when changing patches | [Write on the instrument](user-guide.md#editing-and-writing-a-patch) | Updates the selected internal destination. Check the slot before confirming. |
| Open a particular setup later | **Options → Save current state** | Creates a Standalone file. Use **Options → Load a saved state** to open it. |
| Start new instances with this bank | **Config → Save Current State as Default** | Saves a starting copy for this firmware revision across all formats. |
| Keep separate sounds per track | Save the DAW project | The host recalls each plug-in instance. Standalone file commands are absent in the plug-in. |
| Exchange data with another instrument | **SysEx → Save .syx** | Exports [captured firmware messages](midi-and-sysex.md). Start a dump first. |
| Restart while keeping sound memory | **Config → Warm boot** | Restarts the current firmware. Save a backup first if possible. |
| Return to initialized memory | **Config → Cold boot** | Discards current unsaved edits. You will need to reload your bank. |

Standalone normally resumes the previous session. If firmware, media or an interrupted transfer prevents a safe save, the last good entry stays intact. Follow the [recovery steps](state-compatibility.md#standalone-automatic-saving) before quitting. To use the shared starting bank on each launch, select **On launch: Use startup default** in Config. See [startup priority and backups](startup-defaults.md).

[User guide](user-guide.md) · [Documentation](README.md)
