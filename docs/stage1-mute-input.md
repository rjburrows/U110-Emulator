# D20 LCD rendering and wired ALL MUTE bit tests (0.0.13)

**Mapping correction in 0.0.14:** older references here to P1.0..3 as PCM-connected
pins are superseded. They are cartridge SENS inputs through HC04 inverters.
See [current card-sense/MIDI evidence](stage1-card-sense-midi.md). Historical
captures and checkpoints below are preserved rather than rewritten.

This step completes the two agreed activities: match the D20 LCD text rendering
and resolve the native ALL MUTE bit test at 0x6AF1. Firmware now passes that test,
then stops on a full Port 1 byte read at 0x6E3C. The normal patch LCD remains
P-01:Ac.Piano. Sustained native idle is still blocked by the remaining
PCM-connected port inputs; live panel operation, firmware MIDI and audio remain
unfinished. No general Port 1 value is supplied to get past that boundary.

## LCD consistency

The existing default monospaced font at size 21 is retained. Character pitch is
now D20's 14.9 instead of 18; characters use its left-aligned 15 x 31 cells,
35-unit row step, foreground ink/opacity and custom-glyph/dot dimensions.
The 238.5 x 66 two-row cell block is centered in the existing 316 x 76 glass.
The 340 x 98 bezel, 1440 x 148 faceplate and all hardware control positions are
unchanged. Native DDRAM/CGRAM contents are unchanged, including the part glyphs.
No alternate patch-name text is painted into the display.

The comparison used the read-only D20 FrontPanel.cpp, with no custom typeface
override found in its plug-in sources. Both products request the same symbolic
JUCE default monospaced typeface; no particular bundled font or exact hardware
CGROM is claimed. Source digest and matching metrics are recorded in
references/lcd-d20-rendering.json. Actual full-editor and rack PNGs are rendered
by the private JUCE fixture and visually checked for alignment and clipping.

## Powered-board ALL MUTE input

The supplied service notes PDF p.13 show P1.4 (CPU pin 23) and R14's 33 kohm
pull-up to +5 V. PDF p.14 connects ALL MUTE to Q5's DTA114 PNP input. Q5's
emitter/bias network references a positive rail. Its collector drives Q4's NPN
input downstream; Q4's input is not on the P1.4 sense net. No independent
external pull-down is shown on the sensed line.

[ROHM's DTA114-family equivalent circuit](https://fscdn.rohm.com/en/products/databook/datasheet-nrnd/discrete/transistor/digital/dta114ekafra.pdf)
corroborates the PNP input/bias topology. This is family-level corroboration,
not identification of the exact original package or resistor tolerances.
Together with the [Intel 8096BH quasi-bidirectional-port description](https://bitsavers.trailing-edge.com/components/intel/_dataBooks/1990_Intel_16-Bit_Embedded_Controllers.pdf),
the wiring supports a nominal powered-board digital profile: a released P1.4
reads high, and the CPU's low-driving latch reads low. This is a wiring-derived
logic approximation, not a measured voltage, transistor-current simulation or
a chosen PCM-ready flag. Supply ramp, edge settling, faults, leakage and analog
mute/output behavior are outside the profile.

Only JBC/JBS bit 4 targeting P1 is newly admitted. The instruction consumes only
that sensed bit; other byte reads and tests of the PCM-connected bits remain
unsupported. The unchanged imported CPU applies its quasi-bidirectional output
latch to the supplied external high level. No opcode or ROM byte is patched.
The previously proved immediate AND/OR RMW guard is retained.

--mute-sense-low remains an input-independence diagnostic for those guarded
RMW operations. It cannot override the wired bit-test profile with an
unphysical input. Synthetic tests use actual CPU latch writes to exercise both
legitimate driven-low and released-high branch outcomes. --stage1i preserves
the previous refusal of the bit test and its six-second default byte-for-byte;
earlier historical profiles retain their five-second defaults.

## Native checkpoint and fidelity limits

At tick 65,090,598, JBS bit 4, P1 at 0x6AF1 observes the released-high line and
takes its native branch. Firmware then makes two more LED writes. It next stops
at LDB P1 into a CPU register at 0x6E3C, tick 65,094,789, after 2,473,282
instructions started. That full-byte read is incomplete; the connected PCM
pins' semantics have not been invented. Giving the run the full ten-second
budget reaches the same stop, so more execution time alone does not establish
sustained idle.

There is one admitted wired mute bit test and four total admitted Port 1 reads.
The LCD state hash, all 542 completed LCD operations, PCM register state,
3167 wave-table transfers and 27 output-controller writes match the prior
patch-display checkpoint. Only native post-branch CPU/RAM/LED state advances.
The UI still displays a bounded startup snapshot with hardware controls disabled.

The standard trace keeps the first 1000 instruction/device events separately.
--trace-limit 40000 captures all 38002 device events and only the first 40000
instructions, not the full instruction stream. Returned ROM bytes remain
external. Every pre-mute device event matches Stage 1i, and all historical
captures are preserved. Existing PCM-read/LCD timing inferences remain in force.

Public native CPU tests cover both bit-test forms, both output-latch levels,
correct branching, unchanged latch/firmware, diagnostic/quiet invariance and
strict refusal of full-byte/other-bit/other-port reads. Private tests check the
native branch, subsequent stop, peripheral state and longer-budget invariance.
Release/JUCE, sanitizer core/worker and bundle checks are recorded in
references/verification.json; JUCE/wrappers are not sanitized. New bundles are
not installed over the running Logic version.

## Next steps toward audio

The immediate blocker is the full Port 1 read at 0x6E3C. Trace how the firmware
uses the byte and how MB87419-connected pins drive it. Establish actual idle
semantics and feedback before allowing the native loop to proceed. Preserve
strict unknown inputs; a blanket 0xFF return would not establish correct idle.

The first audio acceptance target is one internal-ROM tone played by a MIDI
note, with correct pitch/velocity and a working note-off. The remaining work is:

1. Complete the required PCM pin/register/status feedback and repeatable idle.
2. Retain a continuously clocked CPU/device machine instead of destroying the
   one-shot probe, and deliver host MIDI through the emulated UART with timing.
3. Implement a first PCM voice: enable/start, DC-PCM sample decoding, sample
   stepping, loop/end handling, volume and feedback. Resolve U-110 chip clock
   and frame timing from its own wiring; do not assume CM-32P timing constants.
4. Route and resample rendered output into processBlock for AU/VST3/Standalone,
   keeping ROM loading, blocking I/O and UI work outside the audio callback.
   Validate a deterministic single-voice render and a real host note-on/off.

The present processBlock deliberately clears both audio and MIDI, and the worker
only runs startup. Reaching the patch screen alone cannot produce sound.
Multitimbral playback, output routing/pan, more sample modes and effects follow
independent single-voice and MIDI/audio acceptance.

The parallel D20 working tree now differs from the older pinned snapshot;
its LCD reference source still matches the comparison digest. Those external
changes are recorded in references/d20-external-observation-0.0.13.json and were
not written by this task. Evaluate any newer D20 CPU/runtime changes separately
before audio integration, with provenance and regression evidence; keep the
current U-110 imports and preserved archives pinned until then.
