# D20 menus, power and native SysEx — 0.0.24

The user requested the D20 layout: Config, SysEx, Audition and Tools in the top
right header. Audition occupies the D20 Floppy position. Config, SysEx and Tools
open an editor-owned, instance-scoped settings surface. Escape/Close restores
the compact editor. ROM location and power controls are in Config; direct MIDI
routes are in SysEx; diagnostic text/copy is in Tools. There is no external
Import/Export, Panic, Reload, Send, Receive or Request button.

The read-only D20 PluginEditor and SettingsOverlay are the layout/behavior
reference. The rack remains 1440 × 148. The user explicitly requested one less
column-width on each side of the oversized LCD: bezel width is now 310 (formerly
340), with the 16 actual firmware character cells retained at D20's 21-point font
and 14.9 pitch. Controls move left 30 units and the recovered area widens the
card-slot drawing. Only blank display margins were removed.

## Power

See [Startup default](startup-defaults.md) for the shared bank and standalone launch controls.

Cold boot starts the original firmware with fresh sound RAM, bypassing the saved default. Warm boot restarts it with the latest generation-matched sound RAM,
including temporary edits. Both prepare the replacement on the loader worker,
mute the old engine immediately and activate only the requested generation at an
audio-block boundary. A failed preparation retains the previous valid engine.
The Cold boot tooltip identifies initialization of sound RAM, matching D20's
operation. These are direct Config actions, as in D20. ROMs remain external.

## Native SysEx

The running CPU now receives complete host MIDI SysEx messages and messages from
the selected direct SysEx input. It generates its own replies and bulk dumps to
the selected direct output. Use the original U-110 panel menus to configure
Exclusive/device channel/Memory Protect and initiate dumps. Notes use the host
MIDI input; direct ports are SysEx routes. All inbound direct messages still
flash MIDI activity before filtering. Outgoing replies do not flash inbound MIDI.

Ports start at None and persist for the processor instance across editor closure.
They are not serialized as project MIDI device bindings. Use one receive route
at a time. All OS MIDI opening, closing, sending and pacing occurs on the port
worker. No files, port APIs, new allocations, session locks or engine replacement
are added to processBlock. Captured CPU TX bytes are drained even with no route.
Original ROMs and CPU/LP imports remain unchanged.

The callback-to-worker, worker-to-audio and host FIFOs each hold at most 128 frames;
frames are at most 266 bytes. The audio-to-worker output FIFO holds 32768 bytes.
The firmware owns model/device/checksum/address/protection acceptance. The host
queues bounded complete frames without using the old patch-file parser or an
offline clone. Incoming frames are scheduled at MIDI wire duration with an
optional 120 ms gap (enabled initially); outgoing frames retain wire duration
plus 120 ms pacing. This is frame-level pacing, not measured physical wire timing.

Overflow/oversize/rejected input stops reception. Stop the sender, Reset input,
and replay the complete transfer. Reset input invalidates old input epochs and
retains the output route. Reselect ports after output failure. Selecting None
immediately gates new output; generation/route epochs discard stale traffic after
boot or rerouting. A frame already handed to an OS MIDI driver cannot be recalled.
Native reception is incremental: accepted frames may have already changed RAM if
a later frame is missing or invalid. There is no whole-bank rollback or external
Cancel transaction. Legacy file/candidate helpers remain for offline regression,
but are not linked as a product transfer worker or exposed by the editor.

## Sending SysEx to the Logic Pro software instrument

For SysEx recorded or imported into Logic Pro, use a dedicated macOS **IAC** bus
to reach the U-110 AU's direct SysEx input. Logic can display SysEx events in a
Software Instrument region without delivering them to the AU during playback.
That behavior was reproduced with the D-20 AU, and the same dump played
successfully through IAC. The steps below adapt that workflow for the U-110.
The U-110's host SysEx route is available in hosts that forward those events.

1. In **Audio MIDI Setup**, choose **Window → Show MIDI Studio**, open **IAC
   Driver**, turn on **Device is online**, and add a dedicated bus such as
   **U-110 SysEx**. Click **Apply**.
   [Apple’s IAC setup guide](https://support.apple.com/guide/audio-midi-setup/ams1013/mac)
2. In Logic, put the SysEx events on an **External MIDI** track. Set **MIDI
   Output** to the IAC bus, **MIDI Input** to **Off** to prevent feedback, and
   **MIDI Out Channel** to **All**. Keep notes and CCs on the Software Instrument
   track so their MIDI channels continue to address the U-110 parts.
3. Open the **U-110 AU** on its Software Instrument track. In the emulator's
   **SysEx** panel, select that same bus under **SysEx MIDI In**. Click
   **Refresh ports** if the bus is missing. With a direct input selected, the
   AU ignores SysEx arriving through the host to prevent duplicate messages
   and incomplete host frames from blocking IAC. Notes and controllers
   continue through the host. Select **SysEx MIDI In: None** to receive
   host SysEx again. Leave **Safe incoming SysEx pacing
   (120 ms)** enabled and **SysEx MIDI Out** at **None** for a one-way transfer.
   The AU's direct input opens the bus independently of the Logic track's MIDI
   input selector. Port selections belong to the instance, so select the bus
   again after reopening the project.
4. Enable **Exclusive**, match the dump's Roland device ID, and check **Memory
   Protect** before receiving writes. Start playback before the first SysEx
   event and leave time for the paced queue to drain before the first notes.
   Watch the **MIDI MESSAGE** indicator and **Received** counter for arrival,
   then check the expected patch on the panel or read it back to confirm that
   the firmware applied it.

A SysEx utility on the same Mac can also send directly to the AU by targeting
the same IAC bus. For a local `.syx` file, **SysEx → Load .syx** replays it
from inside the emulator and requires no IAC setup. Use one input route per
transfer. The Logic IAC workflow was verified on the D-20. U-110 acceptance
for this path currently covers software endpoints and direct AU wrapper tests.

## Validation and scope

Public editor tests check the four root buttons, nested ROM/boot controls,
menu/page selection, Escape sizing, removed controls, lamps and component bounds.
Software endpoints test bounded queues, overflow/reset, generation invalidation,
exact TX bytes, None and rapid reconfiguration. Original-ROM processor acceptance
covers native RQ1 replies, host DT1 edits/readback, checksum/device filtering,
editor-close route retention, warm/cold boot, the native panel setup dump plus
24 drum-map frames, and its full 128-packet stored-bank dump.
The engine generation stays unchanged during the live transfer. Actual editor
renders were visually checked for panel and three settings pages.

CoreMIDI virtual endpoint testing is unavailable in this environment (-10833).
No physical U-110 is connected. Software endpoint checks do not establish OS MIDI
routing, hardware round trips or acceptance of every setup/map/parameter dump.
Audio remains dry dual mono; the next checkpoint is described in
[output/effects investigation](output-effects-investigation.md).

## D-20 parity update

AU, VST3, and Standalone share the U-110 SysEx controls. The direct MIDI
selectors accept CoreMIDI sources and destinations, including virtual ports
and physical interfaces. CoreMIDI access in a plug-in also depends on its
host. Select one delivery route to a destination so a receiver does not
receive a dump twice. A DAW must expose and preserve host SysEx events to
use the host route.

- **Direct and host MIDI:** Complete incoming frames reach the same live
  firmware receiver. Complete firmware SysEx replies and dumps are returned
  through the host MIDI buffer and sent to the selected direct output.
  The U-110 panel owns device ID, Exclusive, Memory Protect, and bulk actions.
- **Load .syx:** Replays complete frames through the live firmware UART. File
  replay always uses the 120 ms processing gap. The file route accepts up
  to 1 MiB, 8,192 messages and 266 bytes per frame. Firmware decides model,
  device, checksums and addresses. Reset input discards queued replay.
- **Clear capture / Save .syx:** Capture receives the firmware's completed
  frames even when direct output is None. Clear capture before starting an
  original bulk dump and save after it finishes. Capture is per instance,
  capped at 1 MiB and excluded from project state.
- **Config > Zoom:** 75% through 250% in 25-point steps. The compact rack
  and settings scale together, independent of host DPI. The choice survives
  editor reopening on the same processor instance.

File handling and direct MIDI port I/O stay off the callback. Returning host
SysEx can grow the JUCE MIDI buffer owned by the host. The U-110 advances its
live firmware with audio callbacks during playback. After at least 250 ms
without a callback (or two maximum block durations on larger buffers), an
idle worker advances the same firmware in bounded 2 ms slices.
Panel actions, direct MIDI, file replay and capture continue. The JUCE
callback lock serializes the worker, host callbacks and prepare/release
operations. The worker yields between slices so the host can take over.
Host MIDI output is available while the host invokes callbacks. Use direct
MIDI or capture for replies emitted in the idle period. Releasing host audio
clears pending transport data and defers the firmware restart until the next
prepare or until panel or direct SysEx activity needs idle service. For idle
service, the loader worker prepares the reset and hands it back to the firmware
owner. A host callback returning before the replacement is ready keeps its
notes on the current engine and cancels the pending idle reset.
Physical device exchange is deferred for validation only. Port selection
and native bidirectional transport are part of the release scope. PCM
expansion cards are a separate feature.

### Saving after file replay

The last packet can leave the input queue while data is still travelling through the emulated MIDI cable. Saving a user default waits for the cable backlog, a further 120 ms of emulated time and publication of the current battery RAM revision for the active engine. Keep audio processing running during the transfer. This check does not confirm that the firmware accepted the data.
