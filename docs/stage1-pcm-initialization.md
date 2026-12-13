# Stage 1 PCM initialization checkpoint (0.0.4)

Historical checkpoint, preserved by `--stage1c`. See [current LCD work](stage1-lcd.md).

The original v2.03 firmware now passes its PCM startup-write sequence and reaches
its first LCD command. Stage 1 is still incomplete. The new code retains exact
register writes; it does not synthesize audio or emulate PCM-chip status/timing.

## Evidence and limits of the native register layout

The supplied Roland U-110 Service Notes, January 1989, PDF p.6 Fig.1-(b), selects
the PCM interface in the CS3 window `0x1400-0x1BFF`. PDF p.13 shows the CPU/I/O
connection to IC15 MB87419 and the separate sound-ROM/data path. The service
notes do not supply a full internal PCM-register specification.

The exact port subset implemented here is therefore an **inference from the
original reset instructions and their observed bus writes**, corroborated at the
device-family level by [MAME's MB87419/MB87420 implementation](https://github.com/mamedev/mame/blob/master/src/devices/sound/roland_lp.cpp)
and [CM-32P driver](https://github.com/mamedev/mame/blob/master/src/mame/roland/roland_cm32p.cpp).
The related driver uses a different byte layout; copying it directly would not
preserve these U-110 word ports. No MAME source code was copied for this step.

| Native address | Behavior retained in this checkpoint |
| --- | --- |
| 1432, 1436, 143A | Three byte configuration latches, written 00, 21, 64; effects unresolved |
| 143E-143F | Selector word; preserve observed values 33 down to 0 separately; high byte zero |
| 1400-1401, 1404-1405, 1408-1409, 140C-140D | First four selected parameter words |
| 1410-1411, 1414-1415, 1418-1419, 141C-141D | Remaining four selected parameter words |
| 1422-1423, 142A-142B | Startup zero disable-mask writes; nonzero values stop pending playback modeling |

The inherited CPU represents each word write as low-byte then high-byte bus
callbacks. The model preserves both lanes of each parameter word, without
reinterpreting the high lane as another selector/register. Every selector gets
zero for seven words and FFFF at `0x1418-0x1419` during the reset loop.

Selectors 32 and 33 have unresolved special meanings. Their retained records are
not extra voices, and no hardware broadcast/alias semantics are claimed. Future
playback or ROM-read work must resolve those meanings before using their data.
All words being written means only that the model captured their initialization;
it is not a fabricated ready/status indication from the device.

Reads anywhere in the PCM window remain unsupported, even for retained values.
The implementation does not turn this I/O window into RAM or invent readback.
Unmapped write ports, invalid selectors, missing selectors and nonzero enable
writes stop with distinct diagnostics. No sound-chip completion IRQ is generated.

## Original-firmware checkpoint

The first unsupported access is now a write of `0x38` to LCD address `0x1100`
from PC `0x4662`. At that point, 11,982 instructions have started and 294,423
oscillator periods have completed. The final LCD-writing instruction is incomplete.

The model retains 623 PCM byte writes: 3 configuration, 68 selector, 544 parameter
and 8 zero disable-mask writes. All 34 selector records have all eight words
written, with selector 0 left selected. The firmware has made 1,771 backup-RAM
byte writes. It still has not accessed external SRAM by this checkpoint.

The default 120,000-cycle discovery budget was too short for the native delay
loops, so it is now 1,200,000 cycles. Explicit execution/log budgets still work;
raising the default does not bypass a device access or modify firmware.

## Verification

- Public synthetic PCM tests cover word lanes, selector independence, unknown
  initial state, address holes, zero disable writes, activation refusal, absent
  readback, inherited CPU integration and bounded log behavior.
- The private-ROM regression validates every parameter address/value for all
  selectors, plus configuration and mask counts. It checks the default bounded
  trace and a complete 11,982-instruction capture at both floating P2.4 levels.
- RAM, CPU general-register and PCM retained-state hashes match across repeats
  and diagnostic pin levels. Logging disabled preserves the same state.
- `--stage0`, `--stage1a` and `--stage1b` reproduce all three historical captures
  byte-for-byte. The imported CPU and original D-20/source-ROM folders are unchanged.

Evidence is in `references/stage1c-reset-trace.jsonl`,
`stage1c-reset-full.jsonl` and `pcm-initialization-summary.json`.

## Next work

Implement the LCD bus interface, command/data decoding, busy behavior and any
required I/O-gate timing from the wiring and original firmware. Begin with the
write at `0x1100`; do not skip delays or fake display-ready interrupts. Capture
the firmware-written banner and determine the next unsupported device. Normal
screen navigation and retained patch state remain separate acceptance gates.

Audio and the JUCE AU/VST3/Standalone targets follow engine bring-up. They are
not included in this command-line discovery checkpoint.
