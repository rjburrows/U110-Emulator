# Dry output routing checkpoint — 0.0.25 development

Historical engine-only checkpoint. The [0.0.26 host bridge](host-multi-output.md)
now exposes the established profiles as optional AU/VST3 dry buses; its remaining
effect/analog limits still apply.

The native engine can now render six isolated linear dry streams alongside its
existing mix. This is an engine checkpoint: AU/VST3 still expose their existing
mix pair. Optional host buses and analog mix/jack normaling are subsequent work.
The current user-facing audio and panel behavior are preserved.

## Recovered mono grouping

The original firmware changes LP configuration register 0x143A together with the
eight BU3905 routing latches. For established non-effect profiles, bits 5–6 select
accumulation groups of 32, 16, 8 or 4 voices. The group endpoint maps to a controller
slot as `((lastVoice / 4) + 2) & 7`. Each latch bit selects one of the six output
streams. Voice zero remains reserved by firmware, leaving 31 playable selectors.

This is an inferred frame-level model, independently cross-checked against native
allocator pools, actual OUTPUT ASGN settings and the owner's mode table. It is
not a measured DAC clock/slot waveform. Primary references remain the supplied
January 1989 service notes, printed page 7 (eight output slots), its output
schematics, and the owner's manual, printed page 56. The related MAME LP reference
still sums voices to two identical outputs; its provisional register assumptions
were not adopted as this routing model.

Examples match the documented modes: mode 8 partitions voices 15/16 between
outputs 1/2; mode 20 partitions 7/8/4/4/4/4 across all six; mode 22 sends its shared
31-voice mono group to both outputs 1/2. Unavailable groups allocate no voices and
remain silent. Routing follows the firmware's selected voice pools, not MIDI
channel numbers or fixed part numbers.

## API and bounds

`Machine::renderBounded` and `NativeEngine::render` accept an optional six-pointer
dry-output array and availability flag. All streams advance during the same CPU/
LP render and use the same host-rate interpolation. They are linear engine units,
before master trim and mix saturation. The hardware master control affects MIX/
headphones rather than the independent outputs. Absolute analog gain, filtering,
DAC saturation and jack-normalled mix contributions remain unresolved.

The mixer uses fixed arrays and 64-bit sums; no allocation, locks, files, external
MIDI APIs or boot work is added to rendering. Unsupported profiles return false
availability and zero dry samples without changing native CPU execution or the
existing mix. A caller must honor that availability flag. The 15 effect-enabled
modes 21,23,...49 remain unavailable in this dry API: their low configuration bits
have not been decoded and no stereo routing is guessed. Established values for
all three LP configuration latches, eight routes and controller control are
required. Imported CPU/LP files and firmware are unchanged.

## Verification

`u110_dry_output_tests` uses synthetic data for documented partitions, output-six
isolation, duplicated mono output and rejection of unresolved/unwritten profiles.
`u110_dry_output_probe ROM_FOLDER` visits all 35 non-effect modes and exercises
all six native OUTPUT ASGN choices: 210 cases, with 40 note-ons per case to cover
allocator pools. It independently compares the selected LCD destination with
allocated selectors, then checks actual rendered stream isolation and silence.
The probe operates original panel/MIDI inputs and emits only derived diagnostics.

`--representative` limits the private probe to modes 1,8,20,22,32,50 for sanitizer
coverage across all accumulation sizes and shared/independent destinations.
Native-engine tests also check six-stream block-partition identity, supported/
unsupported profiles, invalid-rate clearing and allocation-free optional rendering.
See `references/dry-output-routing-0.0.25.json` for completed run evidence.

## Multitimbral support

AU/VST3 already receive all 16 MIDI channels and implement six timbral parts,
following each patch's native channel assignments. Shared channels support layers;
separate channels support multitimbral playing. Factory multis 60–64 and custom
receive channels/splits/layers are tested. The factory global patch-control
channel is 16; the six performance channels depend on the selected patch.
Six timbral parts do not imply sixteen simultaneous parts. Existing host audio
combines them in the mix pair. This new dry-stream layer is a prerequisite for
optional independent audio buses, not the implementation of MIDI multitimbrality.

Next decode and verify the effect-enabled slot behavior, then connect optional
host buses and the evidenced mix/normaling path; implement stereo chorus/tremolo
without changing original firmware or substituting an unrelated effect.
