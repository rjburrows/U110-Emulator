# Output-controller writes and first native patch display (0.0.12)

**Mapping correction in 0.0.14:** older references here to P1.0..3 as PCM-connected
pins are superseded. They are cartridge SENS inputs through HC04 inverters.
See [current card-sense/MIDI evidence](stage1-card-sense-midi.md). Historical
captures and checkpoints below are preserved rather than rewritten.

Historical 0.0.12 checkpoint, preserved by --stage1i. The planned LCD/mute
activities below are completed/investigated in [0.0.13](stage1-mute-input.md).

The unpatched v2.03 firmware now reaches its own normal patch display:

    P-01:Ac.Piano
    MIDI [native custom glyphs and part indicators]

This establishes the initial ROM patch-display milestone, not a continuously
running instrument or complete hardware boot. The next strict stop is a Port 1
bit-4 test at PC 0x6AF1. General sensed ALL MUTE input is still unsupported.
Live panel interaction, retained patch state, MIDI and audio remain unfinished.
The shared AU/VST3/Standalone loader now presents this actual LCD snapshot.

## CS6 device and primary evidence

The supplied January 1989 service notes PDF p.6 maps CS6 at 0x1F00..0x1FFF.
PDF p.14 connects that select and WR to the BU3905S output controller. PDF p.7,
Fig.3, shows its decoder, 64-bit routing latch, slot selector and complementary
output-control signals feeding the analog sample/hold paths. This supports an
eight-byte routing-latch interface, not generic RAM over the CS6 window.

There is inconsistent IC numbering in the notes: the description uses IC6;
the schematic block is printed IC26 with a handwritten IC6 correction. This
step identifies the device by BU3905S, its CS6 connection and pin wiring.

The [Roland S-220 service notes' BU3905S pin table](https://www.synfo.nl/servicemanuals/Roland/ROLAND_S-220_SERVICE_NOTES.pdf)
corroborates the same part's data/address pins. On the U-110 schematic, pins
6/7/8/9/10/12 carry D5..D0; D7/D6 at pins 4/5 are grounded. A3..A0 use pins
13..16. Thus the CPU supplies six data bits and four decoded register-address
bits. Upper CPU address bits within CS6 alias those same pins; upper data bits
do not reach the device. Latch contents retain only bus_value & 0x3F.

The inspected [MAME BU3905 skeleton](https://github.com/mamedev/mame/blob/master/src/mame/roland/bu3905.cpp)
logs writes without implementing them. It was not adopted as device behavior.
No MAME code is imported in this step; the new helper follows the primary block
diagram, wiring and observed U-110 software writes.

## Restricted write interface

Registers 0..7 independently retain eight routing bytes and their known masks.
The native routine at 0xB721 first writes 1 to register 8, then writes registers
0 through 7 from its firmware routing table. Register 8's observed value 1 is
retained separately as a startup control latch. Its internal selector/timing
effects are unresolved; other connected control values stop explicitly.
Addresses 9..15 also stop. Unsupported writes leave the controller unchanged.
Reads remain unsupported, even when a latch has been written.

Unknown initial latch contents are tracked separately from written zeros. The
model records all writes and exposes a state hash; it does not discard commands
or pretend the device is a read/write memory array. It does not model CH/EN/AX
clocking, Q/Q-bar timing, DAC sample/hold, analog switching, gain, pan or output
routing of an audio stream. Those require a later PCM/analog-output model.
Only the evidenced CPU initialization interface is implemented here.

## Native boot-display evidence

The firmware executes three complete nine-write groups: control 1 followed by
routing bytes [0, 3, 0, 0, 0, 0, 0, 0]. Totals are 27 accepted writes, 24 routing
writes and three control writes. Every route latch is known at the checkpoint.

The cold diagnostic zero-RAM state triggers the firmware's own memory
initialization. At five emulated seconds the LCD reads Mem Initialized on its
second row. Continuing allows that native delay to finish and the ROM itself
writes P-01:Ac.Piano, plus MIDI/part indicators using uploaded custom glyphs.
No patch-name string is supplied by the emulator or painted over the LCD.
This does not establish power-off retention or correctness of every preset.

The new current default execution ceiling is six seconds (72 million oscillator
periods), within the existing ten-second CLI maximum. Historical profiles keep
their original five-second default; explicit --cycles always takes precedence.
This preserves their byte-identical negative controls and checkpoints. The
five-second current-profile capture is also retained to document the transition.

The next unsupported access is JBS bit 4, P1 at 0x6AF1, tick 65,090,598, after
2,473,033 instructions started (about 5.42 emulated seconds). The bit test is
incomplete: no sensed level is supplied. Both prior diagnostic ALL MUTE input
hypotheses still stop here with identical state. A displayed patch therefore
must not be interpreted as complete startup, active sound or general Port 1 input.

The LCD has completed 542 operations: 61 commands and 481 data writes, with
all 64 CGRAM rows known and no pending completion edges. Other counters are
16770 PCM writes, 3167 wave-table reads, 185 idle panel reads, 28357 backup-RAM
writes and 15616 external-RAM writes. The earlier PCM read/lookahead and LCD
timing inferences are unchanged. The approved faceplate/oversized LCD geometry
is unchanged, and hardware controls remain disabled in the one-shot loader.

## Acceptance and next work

Public tests cover independent latches, grounded data bits, all physical address
aliases, initial unknown state, unsupported commands/holes, strict readback,
native CPU stores, quiet logging and historical refusal. Synthetic fixtures
contain no Roland bytes.

Private regressions preserve every pre-CS6 device event and all historical
captures through --stage1h. They check all 27 controller writes, the native
initialization-to-patch display transition, all 3167 returned wave bytes against
external raw-dump fingerprints, both mute/P2.4 hypotheses, quiet state and the
new strict stop. Returned ROM data remains external to distributed traces.

The standard capture is bounded to 1000 instruction/device events separately.
--trace-limit 40000 captures all 37999 device events and only the first 40000
instructions, not the full instruction stream. The screenshot is an actual JUCE
editor render after ROM loading. Release, sanitizer core/worker and actual
VST3/direct-AU results are recorded in references/verification.json. The original
D20/JUCE/ROM trees and installed Logic bundles are unchanged.

## Next development step

Include both activities in the next implementation step:

1. **Match the D20 LCD rendering for readability and consistency.** User-approved
   follow-up: retain the existing default monospaced font at size 21, and match
   D20's 14.9-unit character pitch, 15 x 31 left-aligned character cells and
   corresponding custom-glyph/dot rendering. Center the two-row character block
   within the existing oversized LCD. Preserve the 340 x 98 bezel, 1440 x 148
   faceplate and approved component positions. Preserve all native DDRAM/CGRAM
   contents. Verify the actual editor render against the read-only D20 reference.
2. **Resolve the sensed ALL MUTE input** and investigate sustained native idle.
   Continue from the existing strict Port 1 bit-test boundary below.

Next resolve the physical ALL MUTE sensed input required by the native bit test
at 0x6AF1. Retain the distinction between quasi-bidirectional latch and pin level;
do not supply a chosen input simply to reach the next loop. Then establish
sustained native idle and interactive button processing before claiming a live
booted machine. MIDI and audio each need separate acceptance.
