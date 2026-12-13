# Stage 1 boot bus: first device checkpoint (0.0.2)

**Mapping correction in 0.0.14:** older references here to P1.0..3 as PCM-connected
pins are superseded. They are cartridge SENS inputs through HC04 inverters.
See [current card-sense/MIDI evidence](stage1-card-sense-midi.md). Historical
captures and checkpoints below are preserved rather than rewritten.

Historical checkpoint; current development is in `stage1-banked-memory.md`.

Stage 1 remains in progress. This version implements the first supported board
outputs and advances the original firmware to its next unresolved input.

## Hardware evidence and behavior

Roland U-110 Service Notes, January 1989, supplied PDF:

- PDF page 6, Fig. 1-(b): `0x1200-0x12FF` selects the LED circuit. It is one
  device-select window, not 256 bytes of RAM.
- PDF page 13 (printed p.13, left main-board schematic): IC5 is a 74HC74 dual
  flip-flop. D0 and D1 drive its two data inputs; LED WR clocks the device.
  The two outputs reach LED D0/D1 through the 220-ohm paths and switch-board CN3.
- PDF page 16 (printed p.14, left power/switch-board schematic): switch-board
  D1 is Part/Jump and D2 is Edit/Exit. Their common anodes connect to +5 V, so
  a low output turns an indicator on. LED D0 controls D1; LED D1 controls D2.
- PDF page 13: CPU P1.0-P1.3 connect to the MB87419 control inputs. P1.5-P1.7
  are unconnected; the 0.0.3 wiring review corrected the original note about
  P1.4, which is connected to ALL MUTE. The model retains the entire written
  Port 1 latch, including that bit. It retains the PCM output levels for future
  PCM work; it does not generate sound-chip acknowledgments or status.

The model therefore stores only two LED bits. Upper data bits have no effect on
the indicators. The write-only latch has no invented readback path; reads of
this window still stop. Its power-up state is unknown until firmware writes it,
and JSON summaries use null for unknown on/off states. Writes within the entire
service-note LED select window act on the same latch. Latch timing is represented
at CPU bus callbacks, not as individual electrical transitions.

## Original-firmware result

The firmware's instruction at `0x4373` writes a word of `0xFFFF` to `0x1200`.
The inherited CPU emits byte writes at `0x1200` and `0x1201`; both select the
same latch and leave both panel indicators off. The following Port 1 write
reasserts `0xFF`, including all four connected PCM-control levels high.

Execution reaches instruction `0x4390`, a read-modify-write of Port 2 that clears
bit 7. The probe stops at its read, at 399 completed oscillator periods and
23 instructions started. It does not substitute a guessed Port 2 value.

`references/stage1-reset-trace.jsonl` records the verified run. The private-ROM
regression checks two independent runs against it and also reproduces the
historical `references/reset-trace.jsonl` byte-for-byte with `--stage0`.

## Validation

Synthetic tests cover LED polarity, independent indicators, window boundaries,
mirrored writes, ignored high bits, unknown initial state, absent readback,
instance isolation, bounded device logs and strict next-device behavior. PCM
control-pin tests verify retained output state while mapped PCM access stays
unmodeled. The optional private-ROM regression checks actual firmware writes,
the current/historical stop records and trace-file protection.

## Next work

Resolve Port 2 pin levels and its read-modify-write semantics from the CPU and
main-board wiring. Map the bank-controlled `0xE000-0xFFFF` external RAM window,
including its backing, aliases and retention, before allowing the firmware's
bank change. Then implement LCD and switch-scan behavior as reached by execution.

No normal-screen boot, retained patch state, incoming MIDI or audio is claimed.
