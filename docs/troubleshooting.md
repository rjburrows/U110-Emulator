# Troubleshooting

Start with **Audition**. If it plays, the emulator can produce sound. Check your incoming MIDI route and the selected patch next. If it is silent, start with the first row below.

| Symptom | What to check |
| --- | --- |
| No sound, even with Audition | Wait for **U110 Ready**. Check [ROM selection](installation.md#rom-selection), volume, the Standalone audio device or DAW track output, and the stereo Mix. Try the initialized piano on a fresh instance. |
| Audition plays but the keyboard is silent | Enable the keyboard in Standalone or monitor the instrument track in the DAW. Match its MIDI channel to an active part and check the key range. Direct SysEx ports carry patch data. Send notes to the instrument. |
| Logic Pro cannot find the instrument | Confirm the AU component is in one [Components folder](installation.md#install-on-macos). Close Logic before moving duplicate copies. Reopen Logic, find **MIDI Vintage → U-110 Emulator** in Plug-in Manager and rescan if needed. |
| Only Ac.Piano or unexpected patches | Initialized memory can differ from a factory bank. [Load your own dump](midi-and-sysex.md) and verify the sounds before saving a default. |
| Notes disappear in a layer | Solo each part and check key ranges, receive channels and voice groups. See [part allocation](part-editing-and-allocation.md). |
| The mix sounds doubled | Mix contains all parts. Mute it while monitoring the same parts through their [independent outputs](host-multi-output.md). |
| Mix plays but an auxiliary is silent | Enable the aux in the host, select a dry mode and check the part’s **OUTPUT ASGN**. The 15 effects modes provide Mix only. |
| MIDI flashes but the patch does not change | Check Exclusive, the device ID and Memory Protect. Confirm the sender is addressing the intended patch. Recall a written patch or request it back. A flashing light confirms traffic only. |
| Logic shows SysEx events but nothing arrives | Use an [External MIDI track and IAC](midi-and-sysex.md#sending-sysex-to-the-logic-pro-software-instrument). Reselect the direct input after reopening the project. Use a single route for each transfer. |
| A transfer stops or reports a bad frame | Stop the sender first. Choose **SysEx → Reset input** and replay the entire transfer with safe pacing enabled. Earlier packets may already have changed memory. For output errors, reselect the port before sending again. |
| A file will not load | **Load .syx** accepts raw SysEx. Play a MIDI file containing SysEx through a sequencer. Check [file limits](midi-and-sysex.md#native-sysex) and file access. |
| Illegal, duplicate or unavailable card | Check the [card image](pcm-card-inventory.md). Remove the existing copy before moving it to another slot. For a moved image, use **Config → Locate Missing Files** in 0.0.39. In 0.0.38 reinsert it in its original slot. |
| An unexpected patch opens | Check the status bar for **Loaded Previous state**, **Loaded User Default** or **Initialised Memory**. See [startup priority](startup-defaults.md#startup-priority). |
| A project cannot restore its sound | Keep the original project. Relink the ROM folder in **Config** and reopen a copy. Use **Discard Unresolved State** only if you intend future saves to replace the preserved state. |

## Playback stopped

1. Stop playback and any incoming transfers. Open **Tools → Copy diagnostics** before restarting the engine.
2. Save any sounds you can still retrieve. Try **Config → Warm boot** to preserve sound memory.
3. If the fault returns, keep a backup before trying **Cold boot**. It resets the current sound memory, including unsaved edits. Restore your saved bank or user default afterward.

![Tools showing engine and transfer diagnostics](images/u110-tools.png)

For transport dropouts, try a larger buffer, then compare a single instance with the full project. See [latency and dropouts](standalone.md#latency-and-dropouts).

## Reporting a problem

In 0.0.39, **Tools → Copy diagnostics** includes the Git revision, architecture, host, maximum block size, sample rate, late callbacks, lock deferrals, submission counts and direct input status. A late block exceeded its sample-time budget. A deferral means the audio callback could not immediately take ownership of the engine. If either counter increases, try a larger buffer and check the number of active instances. After a MIDI overflow, reduce input density and replay the affected section.

In 0.0.39, **Tools → About** shows the version, build identifier, firmware and licence links. **Copy diagnostics** copies the OS, format, firmware, output layout, error codes, transfer counters and card identities. Folder paths, port names and raw status messages are excluded. Earlier builds can include private paths.

Review the text before sharing. Remove any identifying information, including details in screenshots. Include the version, firmware revision, operating system, processor, host, plug-in format, output layout, sample rate, buffer size and steps that reproduce the problem. Mention the LCD message and whether reopening the editor helped.

Follow [Contributing](../CONTRIBUTING.md) for ordinary reports and [Security](../SECURITY.md) for sensitive issues. Keep ROMs, dumps, saved memory and personal projects private.

[User guide](user-guide.md) · [Known limitations](known-limitations.md)
