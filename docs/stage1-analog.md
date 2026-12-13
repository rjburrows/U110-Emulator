# Stage 1 analog-input checkpoint (0.0.6)

The original v2.03 firmware now completes its battery-voltage conversion and
advances to its first switch-scanning read at `0x1300`, PC `0x4118`. Stage 1 is
still incomplete. The startup banner appears and is subsequently cleared by the
firmware; there is no normal patch screen, panel navigation, MIDI or sound yet.

## Board inputs from the service notes

The January 1989 service notes, PDF p.13, show BA1's positive terminal connected
through R15 (100 kohm) to IC4b's non-inverting input. IC4b is wired as a unity-gain
buffer, with its output feeding CPU P0.0/ACH0, pin 6. D4/D5 clamp that output.
The same sheet connects P0.1 through P0.7 to digital ground and VREF to the
nominal +5 V rail. This is battery sensing, rather than an invented battery-good
bit or a fixed full-scale ADC response. Digital Port 0 reads remain unsupported.

The powered-board profile uses an ideal buffer, a static 3000 mV battery input
and a 5000 mV reference. Its input sample is `min(1023, floor(mV * 1024 / 5000))`,
so the default ACH0 sample is 614; the seven grounded channels return zero.
`--battery-mv 0..5000` selects an explicit diagnostic voltage. Values above the
reference are rejected. Rail startup/decay, battery discharge, noise, component
error, analog settling and SRAM retention during power-off are not modeled.
The nominal voltage is a selectable simulation input, not a measured battery.

## Separately recorded ADC clock-unit correction

The pinned CPU scheduled completion at `current_time + 88`, although its scheduler
uses oscillator periods and its instruction state-time multiplier is three. Intel
specifies 88 state times per ten-bit conversion in its
[1990 embedded-controller handbook, 8096BH hardware-design section 3.1](https://www.bitsavers.org/components/intel/_dataBooks/1990_Intel_16-Bit_Embedded_Controllers.pdf).
The [1985 Intel microcontroller handbook, internal timings section 2.2.1](https://www.bitsavers.org/components/intel/_dataBooks/1985_Intel_Microcontroller_Handbook.pdf)
specifies three oscillator periods per state. The U-110 build therefore schedules
`current_time + 88 * cycles_scaling`: 264 oscillator periods, or 22 microseconds
at 12 MHz. Command-to-acquisition synchronization and physical timing still need
hardware comparison; this is a corrected conversion interval, not a complete
analog or cycle-accurate CPU model.

All seven imported CPU files remain byte-identical to the D-20 baseline, and the
original D-20 project is unchanged. `cmake/Mcs96AdcTiming.cmake` checks the source
hash, then generates a build-directory derivative containing only this scheduling
change and its comment. `patches/mcs96-adc-clock-units.patch` records the complete
difference. `references/mcs96-adc-timing.json` pins the original and derivative
hashes; the source-pin test checks the patch. The compiled CPU has this local
correction and must not be described as behaviorally identical to the import.
No opcodes, ROM instructions, masking rules or interrupt vectors were patched.

The CPU samples the board on a start command, packs the ten-bit value and channel
in AD_RESULT, holds its busy bit until the deadline, then raises its existing ADC
interrupt source. Native synthetic firmware verifies result packing, grounded
channels, busy duration, level-1 interrupt entry/return and reset. Unspecified
result contents during a conversion and analog acquisition phases are not claimed.

## Original-firmware checkpoint

The native conversion starts at PC `0x44D7`, tick 26,677,002, on channel 0. Its
returned sample is 614. Firmware reads the result after its own wait, then runs
its own voltage comparisons. Diagnostic inputs of 0, 2000, 2500 and 5000 mV
produce distinct samples and corresponding native state differences; the model
does not force the firmware's battery-check branch. These are startup diagnostics,
not acceptance of warning-screen behavior or retained memory after battery loss.

At the next unsupported read the run has started 1,600,910 instructions and
completed 42,856,833 oscillator periods (about 3.57 seconds). It retains the same
623 PCM initialization writes, has completed 452 LCD operations (43 command and
409 data writes), and has uploaded all 64 CGRAM rows. The display is blank because
the firmware has cleared the banner. No switch state is returned at `0x1300`.
The service-note address map, PDF p.6, identifies `0x1300..0x13FF` as SW SCAN CS.

The five-second execution budget is unchanged. The standard log remains bounded
to the first 1000 instruction and device events separately. `--trace-limit 5000`
captures all 1535 device events and only the first 5000 instructions. State and
counters remain identical with logging disabled and at both floating P2.4 levels.

## Acceptance evidence and next work

Six public CTest suites require no Roland files. Release and ASan/UBSan builds
also run the private-ROM regression, including the voltage diagnostics, native
LCD completion pairings, unchanged pre-ADC device history and historical profiles
through `--stage1d`. The previous first-ADC stop remains byte-identical because
that profile stops before starting a modeled conversion. The LCD interrupt
negative control still leaves the display blank without reaching the ADC.

Evidence is in `references/stage1e-reset-trace.jsonl`,
`stage1e-device-trace.jsonl`, `stage1e-no-irq.jsonl`, `analog-input-summary.json`
and `verification.json`. The source ROM/manual folder is read-only and external.

Next, decode switch scanning at `0x1300`, including row selection, input polarity
and shared sense lines. Establish an idle panel from the wiring, then test native
button processing and determine the next hardware boundary. Normal patch display,
patch retention, MIDI and PCM audio remain separate milestones. AU, VST3 and
Standalone remain the JUCE product targets after engine bring-up.
