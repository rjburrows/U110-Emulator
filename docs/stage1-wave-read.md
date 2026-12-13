# Stage 1 wave-ROM transfer profile (0.0.10)

**Mapping correction in 0.0.14:** older references here to P1.0..3 as PCM-connected
pins are superseded. They are cartridge SENS inputs through HC04 inverters.
See [current card-sense/MIDI evidence](stage1-card-sense-midi.md). Historical
captures and checkpoints below are preserved rather than rewritten.

Historical 0.0.10 checkpoint, preserved by --stage1g. See the
[current Port 1 checkpoint](stage1-port1.md).

The original U-110 v2.03 firmware now reads 1560 instrument/sample-table bytes
through PCM port 0x1402. The next strict stop is a CPU Port 1 read at PC 0xB759,
in an ORB #0x10, P1 instruction. The current model does not supply that port
read. Normal patch-screen boot, interactive controls, MIDI and audio remain
incomplete. The AU/VST3/Standalone loader uses this later bounded checkpoint.
The approved faceplate and oversized LCD geometry are unchanged.

## Evidence and inference

Service notes PDF pp.6/13 place IC15 MB87419 on CS3 and show its connection to
the sound-ROM address/data bus. These diagrams do not specify the chip's internal
register protocol. The related BSD-licensed MAME
[CM-32P driver](https://github.com/mamedev/mame/blob/master/src/mame/roland/roland_cm32p.cpp)
and [LP device](https://github.com/mamedev/mame/blob/master/src/devices/sound/roland_lp.cpp)
provide line-mapping facts and a comparison for ROM-table access. The driver
itself contains uncertain readback behavior and hacks. It is corroboration,
not independent proof of physical U-110 pipeline behavior. The project does
not adopt its firmware patches, playback implementation or generic readback.
Attribution and BSD notice are in third_party/pcm-reference/ and bundle licenses.
The inspected master sources were retrieved 2026-11-20, not from a pinned checkout.

The U-110 caller beginning near 0x8133 selects voice 0, programs its address
through 0x1410/0x1414, delays, then reads a byte at 0x8167 from 0x1402 and stores
it through the destination pointer. It programs the requested byte offset minus
two, packed as a 2.14 fixed-point address. Each iteration rewrites the address;
the read is not treated as an auto-incrementing CPU memory port.

The restricted inferred transfer computes:

    low_address = ((programmed_address >> 14) + 2) & 0x3ffff
    logical_address = low_address | ((bank_word & 0x3c00) << 8)

The +2 reflects the caller's explicit address-minus-two convention, consistent
with the related driver. It is a functional lookahead profile; hardware pipeline
stages, fetch arbitration and settling latency have not been measured or modeled.
The read returns data from the original supplied dump, not a fixed ready flag.
This profile must not be described as cycle-accurate PCM hardware emulation.

Raw wave dumps retain scrambled address/data lines. The helper maps the low 19
logical address bits to physical dump lines and maps physical data lines back to
logical bits. These transformations operate only on the requested byte, without
saving decompressed ROM files. The existing 4 MiB raw assembly stays unchanged:
four 512 KiB internal ROMs at 0x000000, 0x100000, 0x200000 and 0x300000.
Odd half-MiB card windows stop explicitly; their existing placeholder bytes are
never returned as fabricated card data. No card-presence or card-load model is added.

Only voice 0, fully known zero mode/rate, known address/bank latches and four
known zero enable-mask bytes are accepted. Special selectors 32/33, other voices,
nonzero rates, mode bits, unknown state, absent/malformed wave maps and unsupported
read ports remain strict. Adjacent 0x1403 and other parameter reads are not given
invented high-byte/status behavior. Nonzero voice activation still stops.

## Original-firmware checkpoint

The first 80-byte transfer reads logical 0x1050..0x109f. It is followed by 180
bytes at 0x0100..0x01b3. This pair repeats six times, totaling 1560 bytes. This
matches six native instrument/sample-table loads on the diagnostic zero-RAM
startup path. It does not establish correct factory patch data or retained RAM.

The stop occurs after 1,676,135 instructions started and 44,406,222 oscillator
periods (about 3.70 seconds at 12 MHz). PCM writes total 8453. There are 13 idle
panel reads, 14583 backup-RAM writes and 8192 external-RAM writes. LCD operations
remain at 43 commands, 409 data writes and 452 completions; the LCD is still blank
after the native startup banner clear. The final Port 1 instruction is incomplete.

The input ROMs and all seven CPU imports remain unchanged. No sound-chip
interrupt or successful-boot signal is fabricated. Host state still stores only
the external folder reference; the worker runs one bounded startup check and
does not retain a live CPU. GUI hardware controls remain disabled.

## Verification

Public synthetic tests cover each address/data wiring basis, bank/boundary
transfers, lookahead wrap, repeated reads, strict cards/unknown/active contexts,
selector isolation, native CPU read/store, unsupported adjacent read and logging
invariance. Fixtures contain no Roland bytes.

The private regression maps every native transfer address back to the external
raw dump using the independently expressed physical-line basis and compares the
resulting 64-bit FNV-1a transfer fingerprint. This is a deterministic regression
fingerprint, not a cryptographic integrity claim; ROM integrity uses SHA-256.
It also checks all 12 transfer ranges, the next stop, RAM/CPU/PCM state and both
floating P2.4 levels. Quiet logs produce the same state. Every pre-transfer device
event matches the preserved Stage 1f history. Profiles through --stage1f retain
byte-identical historical captures.

Distributed traces include transfer addresses and an aggregate fingerprint,
not the returned ROM bytes. The standard log is bounded to the first 1000
instruction/device events. --trace-limit 30000 captures all 27346 device events
and only the first 30000 instructions, not the complete instruction trace.

Release/JUCE tests, ASan/UBSan core/worker tests, external-ROM regressions and
real VST3/direct-AU loading results are in references/verification.json. No new
Logic/Bitwig scan or standalone native relaunch is claimed; installed Logic
remains on 0.0.7.

## Next work

Decode the Port 1 read/modify/write at 0xB759, its connected PCM and ALL MUTE
pins, unconnected inputs, and CPU quasi-bidirectional latch semantics. Establish
which bits the native operation needs before supplying a port value. Then
observe the next boundary and seek the firmware-written normal patch display.
That display, sustained idle operation and MIDI/audio each need their own evidence.
