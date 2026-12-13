# Six-part playback and independent controllers — 0.0.18

Current: all 16 host MIDI channels feed six native timbral parts; patch receive
assignments determine which parts sound. Multitimbral MIDI is already supported.
0.0.25 adds [dry engine streams](dry-output-routing.md); 0.0.26 exposes the
35 established profiles through [optional host buses](host-multi-output.md). The old transmit-sink description below is
historical and is superseded by [0.0.24 native SysEx](d20-menus-native-sysex.md).

0.0.23 adds [custom part editing and allocation acceptance](part-editing-and-allocation.md)
and corrects native LED word transactions. The factory-multi checks below remain
in the regression. Later generated MIDI timing corrections and the dedicated
SysEx utility supersede this checkpoint's old transmit-limit notes.

The original firmware already routes the factory multis once all channel voice
MIDI messages reach it. The pilot's channel-1 CC7 shortcut was applying one host
gain to the entire machine. Removing that intercept lets firmware update the
intended part's native voice levels; the master knob remains a separate host trim.
No RAM part-layout guesses, voice-owner heuristic or firmware patch is used.

Choose your ROM folder (native-only from 0.0.19), then use Inc/Dec to reach patches 60–64, or send Program
Change 59–63 on the factory control channel 16. These multis receive performance
MIDI on channels 10, 2, 1, 3, 4 and 5. The part ordering can differ between patches;
the live LCD shows the firmware assignments. Use key 36 on the percussion channel
10 and key 60 for the other test parts. Channel 16 selects the global patch and
is not a performance channel in these factory multis.

## Verification

`u110_parts_probe ROM_FOLDER` performs the following bounded private-ROM checks:

- All six active channels sound and release independently in each of the five
  factory multis: 30 individual cases. The unassigned channel 16 remains silent.
- All six parts sound together in each multi and free all native voices after
  balanced note-offs: five simultaneous cases, with no UART/fault failures.
- Multi-Set1 sustain on channel 1 keeps its piano voices while channel 3 releases;
  pedal-up frees the remaining voices. All Notes Off on channel 1 releases that
  part while channel 3 stays sounding, then channel 3 All Notes Off clears it.
- Channel-1 pitch bend changes its native pitch-step registers while leaving
  channel-3 steps unchanged.
- CC7 is tested on every active channel: value 0 reduces that part below one
  percent of its full-level peak, while a different part still produces audio.
  Value 127 restores it for subsequent cases. The imported LP renderer has a small
  quantization floor at zero part level; zero CC7 is not asserted as bit-zero audio.

The probe emits numeric metrics and pass/fail JSON, not audio or RAM dumps.
Public CTest remains runnable without Roland files. The original native engine,
processor, state and AU/VST3 wrapper acceptance are retained alongside this audit.

## Scope

This verifies factory-multi reception and the listed controller isolation cases.
It does not claim every controller is enabled for every part or every factory tone.
A sustained key does not guarantee indefinite audio for a naturally decaying tone.
Custom channel maps, split/layer ranges, part tone edits and overload/voice-stealing
stress need additional acceptance. Physical output assignments, stereo effects,
PCM cards and SysEx remain pending. Audio is the existing dry dual-mono LP mix.
The physical frame divider and analog path remain unmeasured.

From 0.0.19 the native engine is the only product engine; schema-4 patch state
remains compatible with 0.0.17. No plug-in is installed automatically; validate the new AU in Logic
before replacing your working version in an active project.

## Panel transmission endpoint

Extended Part-button testing reached a native MIDI Out transmission that earlier
diagnostic code rejected. Native playback now treats MIDI Out as disconnected:
it counts each completed byte and lets the existing CPU transmit-completion
status/interrupt path finish. Only the established UART mode/baud configuration is
accepted; historical probes still reject transmission. No transmit bytes are
buffered or exported to a host/device, and no completion status is invented.
Synthetic tests cover strict refusal, delayed completion, one-byte counting and
unsupported configuration; a real-ROM Part-button sequence checks the fault fix.

The imported CPU's fixed 9600-tick transmit timer is retained and is not claimed
as correct 31.25 kbit/s MIDI timing. Live SysEx transmission needs a separately
validated timer/baud implementation, bounded message queues and host MIDI output.
This endpoint is panel fault handling, not a SysEx implementation.
