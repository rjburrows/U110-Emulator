# Empty-card idle, persistent machine and UART MIDI (0.0.14)

The unpatched v2.03 ROM now sustains the normal P-01:Ac.Piano display through
six- and ten-second bounded runs with repeated panel/card scans and no unknown
access. A persistent CPU/device machine also receives a MIDI note through its
UART and reaches the native two-voice piano enable write. AU/VST3/Standalone
still present a startup snapshot and intentionally produce silence. The new
offline PCM experiment produces audio, but its release envelope fails acceptance.

## Corrected board mapping

The earlier identification of P1.0..3 as MB87419 controls was wrong. Re-reading
the supplied January 1989 service notes PDF p.13 shows crossings without junctions:
CPU pins 19..22 lead to IC12 HC04 inverter outputs 2,12,10,8. Their inputs
1,13,11,9 lead to CN5 pins 2..5, labelled SENS 1,3,2,4. RA12's four 10 kohm
resistors bias these sense lines toward digital ground. Thus four absent cards
produce low inverter inputs and high CPU sense inputs. Physical slots 1,2,3,4
map to P1 bits 0,2,1,3. P1.4 retains its powered-board ALL MUTE pull-up profile;
P1.5..7 use the documented quasi-bidirectional weak pull-ups and live CPU latch.

CardSense expresses these external levels; the unchanged CPU applies its output
latch. An attempted low drive against a high external sense output stops as
card_sense_output_contention. Production models four absent cards only; a test
seam checks physical slot wiring, not cartridge loading. Presence is not a PCM
ready flag. The former pcm_control trace/summary names are historical schema
names for the retained Port 1 latch and must not be interpreted as sound status.
Old documents/captures retain their historical inferences, with correction notices.

--stage1j preserves the complete 0.0.13 strict full-byte boundary. Earlier profiles
remain byte-identical. Current, --stage1i and --stage1j defaults are 72M ticks;
older profiles remain 60M. The general PCM register/status boundary stays strict.

## Persistent execution and MIDI evidence

Machine retains the imported CPU, RAM, devices, immutable ROM references and a
fixed 8192-byte MIDI cable queue across advanceTo calls. Deadlines are absolute
12-MHz oscillator ticks; instruction overshoot carries across slices. Unsupported
hardware or an instruction cap terminally halts the machine; a cycle deadline is
resumable. Snapshot copying and SHA hashing are explicit diagnostic work. Caller
ROMs/log stream must outlive the single-owner, noncopyable machine.

A ten-bit MIDI byte takes 3840 CPU ticks at 31.25 kbit/s. Queued messages serialize
on one cable. Delivery occurs at the first instruction boundary at or after byte
completion, without waiting for an unread SBUF. The inherited CPU reports real
buffer overruns; the scheduler does not stretch cable timing to hide them. Disabled
RX drops completed bytes. Other baud/mode profiles stop; the native observed
SP_CON=9, BAUD=0x8005 is admitted. This is byte-timed UART input, not a bit-level
serial/framing/line-voltage simulation. RX pin reads outside existing guarded
Port 2 operations remain unsupported.

u110_midi_probe loads the external ROMs, advances to 72,000,018 ticks, then sends
90 3C 64 (channel 1, note 60, velocity 100). All three bytes arrive at scheduled
3840-tick intervals with no overrun. Firmware programs selectors 1 and 2 and
attempts mask 6 at 0x1422, PC 0x6AE9, tick 72,042,648. The conservative device
model stops there. Its captured post-startup events contain no returned ROM bytes.
Startup logging is discarded, while event counters remain cumulative.

The loader worker now retains this machine with its validated ROMs, but does not
clock it after the startup check. The UI remains an immutable startup snapshot.
Failure/replacement semantics and host state (external folder reference only) are
unchanged. Host MIDI is still consumed without being forwarded to a machine.
No live control, patch retention or host-audio claim follows from the CLI test.

## Experimental PCM render and failed release check

An explicit u110_midi_probe ROM_FOLDER --experimental-audio [NEW_WAV_FILE] enables
a separate offline path. It uses the unmodified GPL-3.0 LP source and interpolation
table from The Usual Suspects' gearmulator commit
be9d54a039f64fbedd4544cae0457b7bf95a715d. See references/lp-reference.json and
third_party/88emu-lp/NOTICE.md. Its newer parameter-RAM, ramp and readback model
replaces the older MAME reference's inaccurate fixed-volume interpretation for
this experiment only. It is not enabled in the host or normal boot probe.

The local adapter maps U-110 little-endian parameter pairs, four enable groups,
parameter-read requests/latches, and completion indices. Special selectors 32/33
remain distinct initialization storage and are not aliased onto playable voices.
The IRQ connection uses the related-device EXTINT profile and remains part of
experimental board validation; it is not asserted as an independently measured
U-110 connection/timing result. Reads without a matching latch/event stop.
Absent card banks stop at enable and on subsequent active bank changes. Unknown
registers remain strict. Original raw dumps are unscrambled in memory at startup.

PDF p.13 identifies X2 as 34.816 MHz. Combining it with the related LP /1024
frame divisor gives an experimental 34 kHz frame schedule, rationally related to
the 12 MHz CPU as 6000/17 ticks per frame. Frames and MIDI are serviced at CPU
instruction boundaries. A causal linear host-rate conversion follows the LP's
internal four-point interpolation. The mixed diagnostic signal is dual mono at
an explicit /65536 scale; it does not emulate BU3905S output routing, stereo,
effects, DAC/sample-hold, analog reconstruction or output gain calibration.

The first five-second render holds note 60 for one second, sends 80 3C 00, then
renders four seconds of release. It has a peak about 0.398 and nonzero piano
output. Firmware receives note-off and writes new release segments, but both
voices remain enabled and the last-second RMS is about 0.0094. Thus proper
note-off has NOT passed. The native FE/FC ramp commands and the imported negative
rate/target arithmetic need independent resolution. A private FE-immediate
hypothesis also failed and was not adopted. No ROM, CPU or LP source patch and
no invented completion flag is used to make this test pass. WAVs stay local and
are excluded from distributions.

Private Release and sanitizer fixtures also compare complete native CPU/RAM/LCD/PCM
snapshots across irregular startup and MIDI execution slices; both histories match.

Public tests verify slice invariance, fixed wire timing, overrun/disabled-RX/
queue bounds, slot wiring, synthetic PCM bus lanes/readback, nonzero finite output,
block-size invariance and card refusal. Synthetic playback passing is not a
native release-envelope test. Private native golden/regression evidence is
recorded separately in references/verification.json and stage1k-audio-experiment.json.
JUCE and bundle checks verify loader behavior and silence, not audio acceptance.

The next required work is to resolve the U-110 release-ramp encoding/clock and
completion behavior against native firmware and independent chip evidence, then
validate pitch, velocity and a completed note-off. Only then hand a validated
machine to the host audio path with bounded MIDI delivery and safe ownership.
Retain the accepted 1440 x 148 rack, oversized LCD and D20 font metrics.
