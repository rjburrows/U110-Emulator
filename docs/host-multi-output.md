# Independent outputs in AU and VST3

AU and VST3 now expose one stereo **Mix** bus plus six mono buses named
**Multi Out 1 (dry)** through **Multi Out 6 (dry)**. These are the U-110 physical
output groups, not permanently assigned MIDI channels or parts. The original
firmware's OUTPUT ASGN and output mode select the voice pools and destinations.
Six-part multitimbral MIDI remains available on all 16 receive channels.

## Try two outputs

1. Select **Multi-Output (7xStereo)** in Logic Pro and use **+** on the instrument strip to add two auxiliaries. In a VST3 host activate the first two dry buses.
2. Select a dry mode that allows separate assignments. Assign two parts to different output groups under **OUTPUT ASGN**. Play each part alone and check its meter.
3. Mute Mix while listening to the dry taps to avoid hearing the same parts twice. Save the project to retain the host connections.

## Routing in a DAW

Enable the desired independent buses in the host. Select a non-effect output
mode in PATCH > COMMON > OUT: modes 1–20 or even modes 22–50. Set each part's
OUTPUT ASGN through the native panel. The host's first audio bus remains the full
Mix. Native channel assignments determine which MIDI track plays each part.

Mix stays active and contains every part. The independent buses are additional
taps; monitoring Mix and the same individual parts together will double them.
Mute Mix in the host when monitoring those parts only through their independent
buses. This preview does not reproduce physical jack normaling or remove an
individual contribution from Mix when a host bus is activated. Enabled host buses
are not interpreted as plugged hardware jacks. The AU wrapper initializes its
output elements according to JUCE's AU conventions; the host controls connections.
In Logic Pro, choose **Multi-Output (7xStereo)**. Each of the six auxiliary
stereo pairs carries the same mono dry tap on its left and right channels.
AU hosts that negotiate mono auxiliary formats continue to receive mono taps.
The processor itself defaults to Mix-only, and VST3 supports explicit Mix-only,
full and sparse arrangements.

Independent streams are linear engine units before master trim and mix
saturation. The master knob affects Mix; it does not attenuate the independent
outputs. Absolute analog levels, DAC clipping, filtering and physical jack
behavior remain uncalibrated. Existing Mix audio remains dry dual mono. Standalone
retains the familiar stereo device path; this milestone targets DAW output buses.

## Effect modes

The fifteen odd modes 21–49 do not yet provide independent audio. Their dry buses
stay silent while the existing Mix remains playable. Tools reports dry buses
ready/inactive and states the non-effect-mode restriction. This is an explicit
preview limit, not a claim of full stereo chorus/tremolo support. Changing patch,
booting, unloading or stopping audio cannot leave old dry samples in the buffers.

The follow-on [effect-control audit](effect-control-investigation.md) records
120 native control endpoints across those modes. Implementing the special
modulation voices is still required; no generic effect or guessed stereo routing
has been added.

## Validation

Actual processor tests cover Mix-only, all six outputs, output-six-only and sparse
outputs 2/6 at 44.1, 48 and 96 kHz. They verify output-six isolation, unused-channel
silence, MIDI event offsets, independent master behavior, balanced release, project
restore, eight-channel block-partition identity and warm/cold boot/unload clearing.
An effect-mode negative case confirms silent optional buses with audible Mix.

Actual VST3 tests verify bus enumeration, Mix-only/full/sparse activation, a
firmware-edited channel-nine/output-six patch, isolation and note release. Direct
AU ABI tests verify seven output elements, mono format, the same native patch,
output-six isolation and render caching when multiple buses are requested at the
same timestamp. These tests do not establish Logic's registration/cache behavior
or a human host session. Strict signatures and source pins are checked separately.
Core/loader sanitizer tests cover bounded optional-buffer clearing; the JUCE
workers and host wrappers are not built with sanitizers in this checkpoint.

[Recording separate outputs](user-guide.md#recording-separate-outputs) · [Validation results](release-readiness.md)
