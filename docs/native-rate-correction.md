# Native release-rate CPU correction

Follow-up: [native clock and reuse](native-clock-and-reuse.md) now validates the
explicit 32 kHz tuning profile and repeated notes, including overlapping releases.

Development after the 0.0.15 audio MVP fixes the cause of the extremely long
native release observed in the previous diagnostic checkpoint. Product playback
still uses the working piano MVP; the installed AU and delivered ZIP are unchanged.

## Root cause and correction

Firmware executes opcode 5F, three-operand indexed unsigned byte multiply, at
PC 64A0 while computing release rate. The imported CPU loads the memory operand
into TMP, then assigns the register operand to TMP, discarding the memory value.
The correct second operation is multiplication. This agrees with the other
unsigned multiply variants and the independent
[MAME opcode definition](https://github.com/mamedev/mame/blob/master/src/devices/cpu/mcs96/mcs96ops.lst).

For C4, velocity 100, held one second:

| Calculation | Original CPU | Corrected CPU |
| --- | ---: | ---: |
| Table operand × register operand | 101 (table operand discarded) | 90 × 101 = 9090 |
| Product after the following shift | 202 | 18180 |
| Rate magnitude before complement | 1 (clamped) | 69 |
| Rate byte written by firmware, voice 1 | FE | BA |
| Both native voices disabled after note-off | 71.47 seconds | 380 ms |

Voice 2 similarly computes 86 × 103 = 8858 instead of 103, yielding rate BC.
No LP rate curve, envelope target, firmware byte or completion signal was changed.
FE can still be a legitimate command in other segments; it must not be globally
replaced or treated as an immediate release shortcut.

`cmake/Mcs96Multiply.cmake` generates a corrected `mcs96ops.hxx` beside the
existing ADC-corrected CPU translation unit. All seven imports and the original
D20 working tree remain untouched. The patch, source hash and derivative hash
are recorded in `references/mcs96-indexed-multiply.json`. Only the multiply
operation changes; inherited addressing/timing and other opcodes are preserved.

## Native results with the unchanged LP model

| Note | Velocity | Hold | Native disable after note-off |
| --- | ---: | ---: | ---: |
| C4 (60) | 100 | 1 second | 380 ms |
| C4 (60) | 40 | 1 second | 360 ms |
| A4 (69) | 100 | 1 second | 340 ms |
| C4 (60) | 100 | 5 seconds | 200 ms |
| A0 (21) | 100 | 1 second | 730 ms |
| C8 (108) | 100 | 1 second | 90 ms |

Observation resolution is 10 ms. Every case receives all six MIDI bytes, reaches
enabled mask zero through firmware handling, and has exact silence in the final
250 ms of a ten-second release window. The old traces are retained as historical
evidence. These are corrected model results, not physical-board measurements.

The experimental Machine still uses its historical 34 kHz frame schedule and
dual-mono diagnostic output. Native tuning/frame timing and host integration
remain separate acceptance work. This correction resolves the demonstrated CPU
arithmetic fault; it does not establish complete sound-chip or analog fidelity.

## Regression and instrumentation

Public CPU fixtures cover unsigned boundary values, long/short indexing,
negative displacement, 16-bit address wrap, absolute addressing, destination
aliasing, source preservation and exactly one memory read. The fixture fails
against the original operations and passes against the generated correction.
Source-pin validation checks both unchanged imports and the exact derivative.

The envelope diagnostic now accepts `--rate-trace 1` to show selected
instruction-entry registers in the hash-validated v2.03 rate-calculation path.
The core tap is generic: at most 32 PCs, 16 unique aligned general-purpose words,
and 5000 records. SFR, unaligned and duplicate word requests are refused. The
tool selects a fixed 500-record budget. Taps neither call CPU register accessors
with peripheral side effects nor alter execution state; public fixtures verify
sample and complete snapshot invariance with the taps enabled.

```sh
build/u110_envelope_probe /absolute/path/to/external/roms --rate-trace 1 --release-ms 10000
```

See `references/native-rate-correction.json` for actual result traces and checks.
No audio or original ROM bytes are distributed. The next engine step is to
validate the native frame/tuning profile and repeated-note reuse before bringing
native firmware-controlled envelopes into host playback.
