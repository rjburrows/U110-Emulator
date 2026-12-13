# Native envelope diagnostic checkpoint (historical, before CPU correction)

Follow-up: [native rate correction](native-rate-correction.md) identifies the
CPU multiplication fault and reduces C4 release from 71.47 seconds to 380 ms.
The timings and investigation below record the original diagnostic checkpoint.

The installed 0.0.15 AU is user-confirmed to load and play. This development
checkpoint adds an offline investigation tool; the working software-envelope
piano remains the product engine. No replacement plug-in installation is needed.

## What the longer run establishes

The earlier four-second release observation was too short to establish whether
the reference ever completes. With the original firmware, unchanged imported LP
kernel and existing experimental 34 kHz scheduler, a longer run reaches a zero
volume, completion IRQ acknowledgement and firmware-issued voice disable.

| Note | Velocity | Hold | Both voices disabled after note-off |
| --- | ---: | ---: | ---: |
| C4 (60) | 100 | 1 second | 71.47 seconds |
| C4 (60) | 40 | 1 second | 16.14 seconds |
| A4 (69) | 100 | 1 second | 49.73 seconds |
| C4 (60) | 100 | 5 seconds | 11.38 seconds |

These are **model timings**, observed on a 10 ms checkpoint grid. They are not
measurements of a Roland unit. Every case receives six UART bytes, finishes with
enabled mask zero and produces exact silence in the final 250 ms of a 120-second
release observation. No forced timeout, software fade, ROM patch or invented IRQ
was used to cause completion.

For the first case the two initial release segments use rate FE, decoded by the
pinned reference as two volume units per frame. The first voice starts at
6,456,064 with target 3,145,728: the model requires 1,655,168 frames, about
48.68 seconds at 34 kHz, for that segment alone. Later FC segments advance four
units per frame. Firmware eventually writes a 90/00 terminal segment, acknowledges
completion and clears the voice-enable bits. This directly narrows the failure
from "no release completion observed" to "eventual completion with excessively
long release in the current model." It does not establish physical IRQ accuracy.

Moving from 34 kHz to the MVP's musically checked 32 kHz changes a fixed-frame
duration by only 6.25%, and makes it longer. A clock-rate change alone cannot
explain a plausible short release from this approximately 71-second result.

## Remaining rate investigation

The firmware path around PC 64F7 complements a clamped positive rate before
committing the negative release command around PC 651F. This is a useful lead
for testing the negative-rate conversion against the positive-rate calculation.
It does not by itself prove how the physical chip decodes that byte. A mirrored
rate curve or an FE-special-case shortcut has **not** been adopted. Preserve the
earlier failed FE-immediate hypothesis and the original source pins.

Independent references checked:

- [Upstream LP implementation](https://github.com/dsp56300/gearmulator/blob/main/source/ronaldo/custom_chips/lp/lp.cpp)
  retains the negative-rate and completion model used by our pinned import.
- [MAME LP implementation](https://github.com/mamedev/mame/blob/master/src/devices/sound/roland_lp.cpp)
  has incomplete envelope/readback handling and cannot validate a replacement
  curve. It is not evidence that changing the imported rates is correct.

The next native-engine step is to trace the firmware rate calculator's inputs
and compare its result against independent chip logic or hardware envelope
measurements. Only then should a corrected model replace any native ramp logic.
Six-part/patch/UI work can build on the playable MVP independently.

## Reproduce

Build the new tool with the ordinary core CMake build, then run:

```sh
build/u110_envelope_probe /absolute/path/to/external/roms --release-ms 120000
build/u110_envelope_probe /absolute/path/to/external/roms --velocity 40 --release-ms 120000
build/u110_envelope_probe /absolute/path/to/external/roms --note 69 --release-ms 120000
build/u110_envelope_probe /absolute/path/to/external/roms --hold-ms 5000 --release-ms 120000
```

Defaults are note 60, velocity 100, a 1000 ms hold, a 10000 ms release observation
and at most 500 semantic events. Note range is 21..108; velocity 1..127; hold
10..5000 ms; release 10..120000 ms; `--trace-limit` is 0..5000. Checkpoints add at
most two records per active voice per second, plus phase endpoints. The tool
does not save ROMs or audio. Exit 0 means eventual disable observed within the
window, 2 means incomplete release, and 1 means an argument/load/render error.
An exit 0 is not hardware fidelity acceptance.

`Machine::voiceEnvelope` exposes a read-only diagnostic of the LP runtime;
conservative machines and voice indices outside 0..31 return no state. Semantic
events independently bound enabled segment commits, enable changes and IRQ
acknowledgements. A budget may truncate semantic events; use the final summary
for completion. Default Machine/probe output is unchanged. Public fixtures
verify the same samples and complete CPU/device snapshots with tracing on/off.

See `references/native-envelope-verification.json` for captured results, scope,
source hashes and validation logs. No generated audio or Roland ROM bytes are
included in those records.
