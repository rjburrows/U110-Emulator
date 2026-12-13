# Stage 1 banked-memory checkpoint (0.0.3)

Historical checkpoint; current work is documented in `stage1-pcm-initialization.md`.

Stage 1 remains in progress. Port 2's bank output and the two SRAM chips are now
modeled. The original firmware advances from 23 to 2,929 instructions started,
stopping on the first unsupported mapped PCM write rather than the bank control.

## Board mapping

Roland U-110 Service Notes, January 1989, supplied PDF:

- PDF p.6, Fig.1-(b): BANK SELECT=1 keeps `0xE000-0xFFFF` in program memory;
  BANK SELECT=0 selects CS9 external memory there. CS8 backup memory is exposed
  at `0x2100-0x3FFF`, while `0x2000-0x20FF` stays program ROM.
- PDF p.13, CPU IC3 and gate array IC8: P2.7 (CPU pin 38) drives BANK SELECT
  (gate-array pin 74). Reset latch `0xC1` comes from the unchanged inherited CPU.
- PDF p.13, IC10/IC11 and IC7c/d: two 8 KiB MB8464A SRAMs have independent
  chip selects. They are separate byte-wide chips, not a concatenated firmware
  image, a word-interleaved RAM pair, or two aliases of the same 8 KiB.
- Their address pins use A0-A12. CS8 indexes physical RAM by `address & 0x1FFF`,
  leaving its first 256 bytes hidden behind the ROM decode. CS9 exposes the
  full other 8 KiB chip. Bank changes retain both arrays without copying bytes.
- P2.1/RXD receives MIDI through IC2 and two HC04 inversions. With no incoming
  MIDI it is idle high. P2.3/T2CLK is grounded. P2.6 has its transistor/LED drive
  and pull-up; P2.7 drives the high-impedance gate input. The output latch and
  pull-ups determine their bank-control readback for the current reset path.
- P2.4/T2RST is NC. P1.4 is wired to ALL MUTE, correcting the previous note
  that grouped it with the unconnected P1.5-P1.7 pins. The full Port 1 latch was
  already retained, so that documentation correction changes no historical trace.

Both SRAM arrays begin at zero as a diagnostic initial condition. No factory
patch initialization, battery health or warm-restart persistence is implied.

## Port read uncertainty

Intel's [8096BH architectural overview, Port 2 table](https://mark-ogden.uk/files/intel/publications/270646-002%20Intel%2016-Bit%20Embedded%20Controllers-Jan90.pdf)
identifies P2.6/P2.7 as quasi-bidirectional and P2.1-P2.4 as inputs. The document
is an Intel publication reproduced by its archive host; its Port 2 section was
available in the indexed source, while full PDF retrieval was size-limited.

The model does not turn the NC input into a claimed physical zero. It admits
only immediate byte AND/OR operations targeting Port 2 for which both possible
P2.4 levels lead to identical writable output bits and identical Z/N flags.
The opcode implementations set the other affected flags identically. A raw
read or uncertainty-sensitive RMW stops at `port2_unresolved_input`.

At `0x4390`, the firmware's AND with `0x7F` passes that check. The inherited CPU
masks writes to `0xE1`, producing `0x41` at both P2.4 levels and selecting the
external SRAM window. No new CPU-core patch, input-ready status, or interrupt
acknowledgment is introduced. General Port 2 input and later PCM interrupt
behavior remain separate work, not inferred from this successful RMW.

## Original firmware and evidence

The current private-ROM checkpoint attempts a zero byte write to `0x1432` from
PC `0x43DA`. It stops at 61,065 completed oscillator ticks and 2,929 instructions
started, with the final write instruction incomplete. Before that point, it
performs 1,731 backup-SRAM byte writes. External SRAM is selected but has not yet
been accessed by this firmware path. The next work is PCM-register initialization,
which precedes the LCD in the currently observed boot order.

`references/stage1b-reset-trace.jsonl` contains the default bounded capture;
`stage1b-reset-full.jsonl` contains all 2,929 instruction events. The regression
compares independent runs and both floating-input levels, including both RAM
SHA-256 values and the CPU's general-register SHA-256. `--stage0` and `--stage1a`
continue to reproduce their historical captures byte-for-byte.

Synthetic tests separately verify ROM/RAM selection at both window boundaries,
chip independence, ROM-write rejection, retention through bank toggles, live CPU
reads and instruction fetches from selected SRAM, and rejection of ambiguous
input reads. The original firmware's current stop alone does not validate the
external SRAM contents or the sound engine.

No complete boot, normal LCD screen, panel navigation, MIDI reception or audio
is claimed. AU, VST3 and Standalone remain the product targets after engine bring-up.
