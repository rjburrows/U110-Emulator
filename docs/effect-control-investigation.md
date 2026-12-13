# Effect control investigation — 0.0.26

`u110_effect_control_probe ROM_FOLDER` exercises the original firmware in every
odd effect mode from 21 through 49. It checks all four chorus/tremolo controls at
0 and 15: 15 modes, 120 endpoints. It verifies LCD values, preserves distinct
special selectors 32/33 and records only derived control-latch values. Optional
`--representative` runs modes 21/23/33. Original ROMs and manuals remain external.

The audit establishes these write relationships across the tested modes:

- Chorus depth zero clears configuration-register bit 3; depth 15 sets it.
- Tremolo depth zero clears configuration-register bit 1; depth 15 sets it.
- The firmware writes envelope-rate/target pairs to the distinct special selectors
  32 and 33. These are not extra playable sample voices or aliases of voices 0/1.
- A displayed rate edit need not immediately change the retained segment word.
  A retained write latch is not evidence of a running modulation oscillator.

The imported LP implementation explicitly states that chorus and tremolo voices
are not modeled. It renders 32 sample voices and does not implement the special
modulation runtimes. See [the pinned source](../third_party/88emu-lp/lp/lp.cpp) and
[its provenance](../third_party/88emu-lp/NOTICE.md). A current upstream source check
confirmed the same stated limit; no upstream update or source modification was
adopted. This prevents treating the remaining profiles as a simple routing-table
extension.

No modulation clock, special-envelope completion interrupt, waveform, depth law
or stereo mixing law is claimed recovered here. In particular, no interrupt is
injected merely to make the firmware advance. The special selectors and their
control latches remain separate and original CPU/LP imports remain byte-identical.

The next effects step must establish the special modulation clocks, envelope/
completion protocol and slot interaction from primary chip evidence and genuine
firmware traces, then validate rate/depth, bypass and stereo response. Until then,
independent host buses support the 35 proven non-effect profiles only, while the
existing Mix remains available in every mode. See [host output scope](host-multi-output.md).

The next investigation adds a repeatable original-firmware service-test probe;
see [the observed DAC boundaries and effects acceptance reference](service-test-investigation.md).

## Full depth sweep and decoded envelope range

Run `u110_effect_control_probe ROM_FOLDER --depth-sweep` for all 16 depth
settings of both effects in each of the 15 effect profiles. This leaves the
factory patch rate settings unchanged. It verifies the LCD and enable bits,
compares the selected effect's retained parameter words against depth zero,
and reports the two firmware re-arm words alongside their decoded ordinary LP
levels and candidate cycle length at one update per audio frame. The probe
uses fresh volatile firmware state and does not install the diagnostic clock.

The 480 cases give the same word pairs at each depth across all 15 profiles.
Depth zero clears the enable bit and yields two zero re-arm words. At depth
one the firmware writes the new rise word to the selected PCM voice immediately.
During the subsequent depth 2–15 edits, the re-arm words update while word 3
retains that depth-one value in the unclocked probe. Of the eight retained
parameter words for the selected effect, only word 3 differs from its value
at depth zero.

| Effect | Depth 1 rise/fall words | Depth 15 rise/fall words | Decoded midpoint range | Decoded span, depth 1 → 15 | Predicted frequency across active depths |
| --- | --- | --- | ---: | ---: | ---: |
| Chorus | `0xd121` / `0xcddf` | `0xdf3e` / `0x8fc2` | 1,008–1,023 | 160 → 1,922 | 1.576–1.714 Hz |
| Tremolo | `0xf141` / `0xedbf` | `0xff5e` / `0xafa2` | 4,032–4,092 | 640 → 7,688 | 6.302–6.854 Hz |

Decoded units are the LP level divided by 8,192. Every active tremolo target
decodes to exactly four times the corresponding chorus target. The centers are
close to 1,024 and 4,096 respectively. This supports testing centered
fixed-point inputs to a digital transfer model. It leaves open which downstream
quantity each input controls and whether these centers represent unity. The
firmware varies the rate codes along with the endpoints, which keeps the
predicted frequency within a narrow range as the depth changes.

The main-board schematic routes a common digital sample bus from the IC16
gate array to DAC IC22, then routes the shared analog DAC output at TP8
through IC24–26 sample-and-hold switches controlled by IC26. Together with the
separate left/right slots found in the output audit, this places the
per-slot sample difference upstream of the analog reconstruction and Mix
circuits. The schematic exposes the chip interfaces. The internal operations
that generate the separate sample values still need evidence before enabling
effects in the product renderer.
