# MIDI and SysEx

Use **SysEx** in Standalone, AU or VST3 to exchange sounds with the running U-110 firmware. For a file on your computer, use **Load .syx**. For a sequencer or editor, choose one route per transfer. Notes and controllers continue through the instrument’s normal MIDI input.

![SysEx input, output, pacing and capture](images/u110-sysex.png)

## Native SysEx

**Back up your sounds before receiving a bank.** The firmware applies messages as they arrive. If a later message is rejected, earlier changes can remain in memory.

1. In the U-110 menus, enable **Exclusive** and match the device ID to the sending device or file. Check **Memory Protect** before writing. Turn it off only when you intend to replace stored sounds.
2. In **SysEx**, choose **Load .syx** for a raw dump, or select a port under **SysEx MIDI In** for an external sender. Leave **Safe incoming SysEx pacing (120 ms)** enabled for a first transfer.
3. Wait for the transfer to finish before playing notes or saving a default. Check the patch name and sound, or request the data back. **MIDI MESSAGE** and **Received** show traffic. The firmware decides whether to accept each message.
4. Restore memory protection after writing. To start new instances with the bank, [save a user default](startup-defaults.md).

Raw files can contain up to 8,192 complete messages and total up to 1 MiB. Each message must start with F0 and end with F7, including both in the 266-byte limit. File playback always adds a 120 ms processing gap. A Standard MIDI File (`.mid`) needs a sequencer.

### Save a firmware dump

1. Open **SysEx** and choose **Clear capture**. Leave **SysEx MIDI Out** at **None** if you only want a file. Select an output to transmit the dump to a receiver.
2. Use the U-110 panel’s **UTIL** menu to start the bulk dump. Choose the data you want to send and confirm on the LCD.
3. Wait for the dump to finish and the captured byte count to stop increasing. Choose **Save .syx** and give the file a new name.

Capture holds up to 1 MiB of complete outgoing messages. Save the file before closing the instance. A project does not store the capture or direct port selections.

## Sending SysEx to the Logic Pro software instrument

Logic can display recorded SysEx events without forwarding them to an AU. Use a dedicated IAC bus to deliver those events directly to the emulator.

1. In **Audio MIDI Setup → Window → Show MIDI Studio**, open **IAC Driver**, enable **Device is online** and create **U110-IN**. Apply the change. See [Apple’s IAC setup guide](https://support.apple.com/guide/audio-midi-setup/ams1013/mac).
2. Place the dump on an **External MIDI** track. Set **MIDI Output** to **U110-IN**, **MIDI Input** to **Off** and **MIDI Out Channel** to **All**. Keep notes and controllers on the Software Instrument track.
3. In the U-110 AU, open **SysEx**. Select **U110-IN** under **SysEx MIDI In** and leave **SysEx MIDI Out** at **None** for one-way playback. Use **Refresh ports** if needed.
4. Start playback before the first message. Leave enough time for the transfer to finish before the first notes. Verify the result on the U-110.

Selecting a direct input makes the AU ignore host SysEx to avoid duplicate or incomplete messages. Choose **None** to receive host SysEx again. Direct ports stay selected while the instance is open, even if you close its editor. Reselect them after reopening the project.

## Connecting Edisyn or another patch editor

For two-way editing, create a second bus named **U110-OUT**. The names describe the direction from the emulator’s perspective. Choose the U-110 editor and match the device IDs.

| Application | Receive from | Send to |
| --- | --- | --- |
| U-110 Emulator | U110-IN | U110-OUT |
| Edisyn | U110-OUT | U110-IN |
| Logic External MIDI track, for playback only | Off | U110-IN |

Use either Logic or the editor as the sender during a transfer. Keep the two directions separate and disable MIDI echo back to the sending bus. Request a patch first. Check its name, change a temporary parameter and request it again before writing to a stored location.

Physical interfaces can use the same routing pattern. For hosts that support SysEx in both directions, you can use host MIDI instead. Avoid sending the same reply through both the host and a direct port. Physical hardware exchange remains unverified.

The direct input takes priority over host SysEx in the AU only. In Standalone and VST3, keep a single active sender to avoid duplicates. File loading remains available.

## Reading the counters

- **Received** shows incoming traffic. A count of ten does not guarantee ten accepted writes.
- **Sent** tracks outgoing messages. **Captured** measures data available for export.
- To confirm a change, play the intended patch or request its contents back.

On Windows use separate input and return ports from your physical interface or installed virtual MIDI driver. Refresh the port list after connecting. The same routing principle applies on macOS.

```text
Instrument track  → notes and controllers → U-110 instrument
External MIDI     → U110-IN              → SysEx MIDI In
Optional receiver ← U110-OUT             ← SysEx MIDI Out
```

## If the transfer stops

Stop the sender, choose **Reset input**, then resend the entire transfer. An incomplete direct message times out after five seconds without progress. For an output error, reselect the output before repeating the dump. If capture fills up, clear it and repeat the dump.

[Power and recovery](user-guide.md#moving-sounds-and-saving-your-setup) · [Troubleshooting](troubleshooting.md) · [Validation scope](release-readiness.md)
