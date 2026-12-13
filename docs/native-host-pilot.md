# Native piano host pilot — historical 0.0.16

Version 0.0.17 extends this pilot with [live panel and patch state](panel-patches.md).
The channel-1, startup-LCD and schema-3 limitations below describe 0.0.16.

AU, VST3 and Standalone now offer **Native piano (ch 1)** beside the ROM utilities.
The checkbox is off by default, retaining the playable piano MVP. Load the external
ROM folder, enable the checkbox, wait for **Native piano ready**, and play MIDI on
channel 1. The worker prepares the replacement before handing it to audio; failed
loads keep the current working engine. Unchecking returns to the MVP.

The approved 1440 x 148 rack, oversized LCD and D20 text metrics are unchanged.
The backend checkbox lives in the utility area. The LCD remains a startup snapshot;
panel editing, live display updates and Config zoom remain future work.

## Native sound and controls

The pilot runs the original v2.03 firmware and unmodified LP renderer at the tested
32 kHz musical profile, with the separately recorded CPU multiply correction. The
firmware allocates voices, derives velocity response, advances amplitude segments,
handles completion and releases notes. This path does not use the MVP note table
or its software attack/decay/release. Output remains bounded dual mono, without
effects, physical routing/VCA/DAC reconstruction or measured silicon frame timing.

Native pilot input is deliberately limited to channel 1 note on/off (including
velocity-zero off), pitch bend, sustain CC64, volume CC7 and all-notes-off CC123.
Other channels/controllers, program changes, SysEx and cards are ignored in this
pilot. Native sustain and bend are firmware-controlled. The volume knob and CC7
provide explicit smoothed host output gains; physical volume/VCA behaviour is not
modeled. The default MVP retains its broader channel/controller support.

CC123 serializes balanced note-off messages for tracked held keys, then sends the
controller through the native UART. This covers a rapid retrigger that can still
be pending allocation when the controller arrives. It never edits chip masks or
fabricates completion. The loop is capped at 64 key releases; excess held-note
counts invoke the same safe reset as Panic. Sustain still follows firmware rules.

Audition sends a channel-1 middle C through firmware. To protect keyboard notes,
it skips a currently held middle C or an active sustain pedal. A keyboard middle C
arriving during Audition releases the test note before forwarding the keyboard
note; the later Audition timeout cannot stop it. The MVP's separate audition lane
remains unchanged. Native Audition automatically releases after half a second.

Panic and channel-1 CC120 mute immediately, then request a worker-built fresh
native machine using retained validated ROM bytes. No file access or cold boot
occurs in the audio callback. Notes sent during that brief reset are ignored.
Reload, engine switching and unload retain block-boundary ownership and worker
destruction; one instance cannot mutate another's CPU, controller or voice state.

## Scheduling and safety

Native startup, ROM validation/decoding, snapshot hashing, object allocation and
destruction happen off `processBlock`. Normal playback renders the prepared CPU
and LP synchronously. This is an explicit native-mode extension to the MVP's
DSP-only callback policy: it avoids asynchronous audio-buffer latency, worker
waits and offline-bounce dependence on worker scheduling.

Every host sample has a maximum of 512 fetched CPU instructions, with a separate
generated no-progress return guard for incomplete imported instruction bodies.
The oscillator deadline normally finishes much earlier. Invalid instructions,
unsupported hardware, exhausted budgets, UART loss or queue overflow mute the
native engine and surface a stopped status. Reload/Panic or the MVP can recover.
The existing exception-based diagnostic stop unwinds faults; this is not a claim
that every exceptional runtime path is allocation-free or hard-real-time safe.

Normal MIDI/render/Audition/Panic paths are checked for zero C++ heap allocations
with both synthetic and actual ROMs. They do not acquire session locks, perform
filesystem access, boot machines, hash snapshots or delete engines. Host MIDI
sample offsets are retained; the native UART serializes bytes at physical MIDI
wire spacing, so intrinsic cable and firmware-processing delay remains. No extra
buffered host latency is added. Normal playback uses identical code for offline
bounce; actual-ROM samples and CPU state match across irregular block partitions.

The generated no-progress guard changes an inner-loop `break` into a return from
`Mcs96Cpu::run`: the old break could repeatedly re-enter a stalled dispatch. The
Machine then terminates it as `cpu_no_progress`. Original imports remain intact;
see `references/mcs96-no-progress-return.json` and its separate patch. Valid boot
and strict MIDI golden traces remain unchanged.

## State and validation

State schema 3 stores external ROM-folder reference, master volume and selected
backend. Schemas 1/2 remain accepted and select the MVP. No ROM, patch RAM, CPU
snapshot or controller state is serialized. Wait for the chosen engine to be
ready before playing or bouncing after a restore. This is not full patch recall.

Tests cover actual processor sample offsets, native note-off and Audition, state
restore, failed replacement, immediate Panic plus worker recovery, and unload.
Native engine tests also cover sustain, bend, CC7 trim, simultaneous chords, rapid
same-key retriggers, all-notes-off, allocation checks and block-size invariance.
Actual AU direct-factory and VST3 wrappers must load the native backend and finish
note-off. Sanitizers cover core/worker/backend tests, not JUCE wrapper code.

The native backend is an optional pilot, not complete U-110 emulation. Keep the
working default MVP available until real-host native acceptance is established.
No installed plug-in is automatically replaced. The local build is ad-hoc signed,
not notarized; a fresh registered DAW scan and user-native audition remain separate
from automated wrapper/processor checks. See `references/native-host-pilot.json`.
