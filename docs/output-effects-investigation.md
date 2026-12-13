# Output/effects investigation — first checkpoint, 0.0.24

After completing the D20 menu revision, development continued with an executable
original-firmware audit for the next output/effects milestone:

```sh
build/u110_output_probe /absolute/path/to/your/ROM/folder
```

The probe operates the real panel switches. It visits all 50 output modes,
checks each LCD mode number, plays/releases a note in every mode, checks finite
bounded playback with voice zero reserved and all eight BU3905 routing latches
known, then exercises all four effect parameter ranges through their native menus.
The derived mode/latch/mask/peak diagnostics contain no ROM or patch-RAM images.

Primary references reviewed locally: U-110 owner's manual, printed pages 56–57
(PDF pages 64–65), and supplied January 1989 service notes, printed pages 7 and
13 (BU3905 diagram, DAC, switches and six reconstruction/output paths). Original
manuals are external and not distributed with this preview.

The owner's mode table distinguishes 20 independent mono-group configurations
from 30 configurations where outputs 1/2 share a group. For the latter, odd modes
have effect-enabled L/R groups; even modes show centered mono M. The table states
that outputs 1/2 form the same voice group. Chorus rate/depth and tremolo rate/depth
are each 0–15. The native audit confirms these menus, rather than treating
independent outputs as six permanently assigned MIDI parts.

Observed examples, from the running firmware after selecting each mode:

| Mode | Eight output-controller latches | Active selectors for the test note |
| --- | --- | --- |
| 21 | 1, 2, 0, 0, 0, 0, 0, 0 | 1 and 2 |
| 22 | 0, 3, 0, 0, 0, 0, 0, 0 | 1 and 2 |
| 23 | 1, 2, 0, 0, 0, 4, 0, 0 | 16 and 17 |
| 24 | 0, 3, 0, 0, 0, 4, 0, 0 | 16 and 17 |

These changing latch patterns and selector pools prohibit a simple permanent
part-to-output mapping. The service diagram shows six physical output-control
lines and multiplexed sample/hold switches. The imported LP already returns 32
individual voice samples; our Machine currently sums them before host resampling.
No imported LP or CPU source needs modification merely to retain those samples.

This checkpoint does **not** decode the full LP-to-BU3905 slot relationship,
connect the analog paths, implement stereo chorus/tremolo or expose independent
host buses. Existing audio remains dry dual mono. Passing a menu/voice audit is
not acceptance of routed/effected audio. Analog tolerances and jack normaling also
remain unmeasured.

Next implement the evidenced slot/group mapping and six dry output streams,
validate isolation across all 50 modes, then connect the firmware-controlled
stereo/effect path and optional AU/VST3 buses. Preserve historical probe goldens,
original imports, bounded rendering, native part-allocation and project tests.
Do not substitute a generic chorus effect or guessed routing table for board
behavior. U-220 wave-ROM 4/5 images remain excluded.

## Paired stereo and mono profile audit

The output probe now compares all 15 effect profiles with their adjacent mono
profiles using current firmware. In every effect profile BU3905 slots 0 and
1 route to outputs 1 and 2 respectively. Within each pair the group-size code
(configuration register 2, bits 5–7) is identical, as are the routing bits
for outputs 3–6 across every slot. This identifies where the two effected
sample streams need to enter the output stage. It leaves the IC15 transfer
from special-envelope level to the two PCM samples open.

For an eventual stereo rendering check, SOUND CHECK supplies a 440 Hz carrier
and service-note figures 5–7 provide analog output reference levels. Figure 5
shows roughly 4 V peak for the ordinary voice, figure 6 shows 1 V and 2 V peak
traces for chorus, and figure 7 shows 0.1 V and 1.4 V peak traces for tremolo.
The figures provide neither a calibrated modulation time axis nor the
per-channel phase, depth law, or place in the PCM path where modulation is
applied. Retain the dry product path until a supported stereo transfer model
can be tested against these references.

## Effect RAM and the remaining stereo transfer

Roland's January 1989 U-110 service notes explicitly label IC17 as effect RAM
in the block diagram (p. 5). The parts and IC data (pp. 3–4) identify a
CXK5814P, a 16-kilobit SRAM with 11 address pins and eight data lines. The
detailed main-board schematic connects it to IC16, the MB87420 PCM gate array
that drives the DAC. The troubleshooting chart also names IC16 and IC17 for
abnormal sound in output mode 21 and associates increased effects quantization
noise with IC16.

This makes a memory-backed digital transfer a stronger candidate than an
isolated adjustment to the ordinary voice pitch or amplitude. The RAM capacity
is 2,048 bytes. If the chip used the entire RAM for one byte per sample at
32 kHz, that would hold 64 ms of history, or 32 ms at two bytes per sample.
These are conditional storage bounds. The diagram does not specify the active
address range, sample format, write cadence, tap count, or how the two effects
share memory. The block diagram depicts only A0–A9 at IC17, so the capacity
alone should not be used as the runtime address mask.

The current MAME LP implementation and upstream 88emu LP kernel supply no
reference effects transfer. For the next diagnostic model, treat IC17 reads,
writes, and the two outgoing IC16 sample slots as separate observables. A
variable history tap is a testable chorus hypothesis. Tap polarity, gain,
quantization and the role of the tremolo envelope remain open.

Sources: [Roland U-110 service notes](https://www.synfo.nl/servicemanuals/Roland/ROLAND_U-110_SERVICE_NOTES.pdf),
[MAME LP source](https://github.com/mamedev/mame/blob/master/src/devices/sound/roland_lp.cpp),
[88emu LP source](https://github.com/dsp56300/gearmulator/blob/main/source/ronaldo/custom_chips/lp/lp.cpp).

### Effect-RAM impulse comparison

Run `python3 tools/effect_transfer_probe.py` for the isolated comparison.
It tests signed 8-bit and 16-bit sample histories in a modeled 2,048-byte RAM.
The model treats the decoded chorus service endpoints as byte offsets and
tests readback across the memory wrap. It emits illustrative sum/difference
slots. Address scaling, sample format, and slot coefficients are explicit
hypotheses.

| Assumed sample format | Delay at low/high service targets | Impulse signature |
| --- | ---: | --- |
| One byte per 32 kHz frame | 21 / 42 ms | Dry impulse followed by opposite-polarity tap in the two slots |
| Two bytes per 32 kHz frame | 10.5 / 21 ms | Same polarity relationship at half the delay |
| Memoryless gain | No delayed sample | No output after the input impulse |

For comparison, treating the tremolo service targets as linear gain with a
unity of 4,096 yields gains of 0.0605–1.9375, a span of 30.10 dB. This is a
prediction to compare with independently calibrated amplitude data. The
service-note sketches lack the timing and phase information needed to select
among the history models or establish stereo coefficients. The probe output
is independent of firmware, imported ROMs, and the product renderer.

For a steady 440 Hz carrier, delay measured by phase alone is ambiguous
modulo approximately 2.273 ms even with both channels captured. The probe
reports that wrapped phase for each candidate endpoint. A stereo recording
of a short transient or an IC17 address/write trace could distinguish
absolute delay and tap polarity without opening the questions of analog
gain calibration or physical MIDI transport.
