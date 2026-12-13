# Panel responsiveness correction — 0.0.21 development

The user reported that 0.0.20 panel buttons sometimes stopped responding after
several clicks, with Panic restoring operation. A deterministic reproduction on
the original external firmware changes patches with Inc while playing channel-1
C4. Use 50 ms down / 150 ms up and note-on every fourth click, note-off two clicks
later. Before the correction, the fourteenth click stops at P-14:Marimba with
native fault 2: `unmodeled_device/read/pcm_rom_read_context`, PC 0x8167,
bus address 0x1402, oscillator tick 103356705. MIDI overruns and disabled drops
are both zero. This demonstrates an emulator read-context fault, not a lost mouse
click. It reproduces the reported symptom; it does not prove every possible
button failure has the same cause.

## Cause and restricted correction

An interrupt can select a sounding voice between reserved voice-0 table setup and
the ROM read. The failing snapshot selects voice 3; the shared bank lanes 2–3 and
address lanes 8–11 were last written by voice 0, while the interrupt updates
frequency/envelope lanes for voice 3. The former guard required selector 0 at
the instant of the read and halted otherwise.

Track the last bus value, known flag and source selector for each parameter lane
separately from retained per-voice parameters. In native playback only, permit a
normal selector 0–31 for this reserved-voice read, using known shared address/bank
lanes written by voice 0. Continue requiring disabled voice 0 and its established
zero-mode/zero-step setup. Unknown or overwritten table lanes, special selectors
32/33, unsupported modes, active voice 0 and card windows remain rejected. The
historical non-playback profile still requires selector 0 and all voices idle.

The shared bus interpretation is consistent with the pinned, unmodified
`third_party/88emu-lp/lp/lp.cpp` implementation: `LP::write` retains shared
register bytes and `LP::read(1)` uses shared bank/address bytes independently of
the selected voice. This is a firmware-supported emulator inference, not a new
physical U-110 measurement or support for arbitrary active-voice ROM reads.
The MAME related-device model differs in its selected-voice read interpretation;
do not use it as proof of this U-110 interrupt case. Neither reference nor firmware
is patched. The existing historical register digest remains unchanged; these
additional runtime bus latches are not host patch-RAM state.

The UI continues to stop safely on faults. Its status now includes the numeric
fault and a short category instead of only a generic Panic instruction. No
automatic Panic or hidden fault clearing is added; patch memory is not rewritten
by this correction.

## Regression coverage

- Public synthetic ROM-transfer tests cover interrupt selector changes and
  unrelated frequency/envelope writes; unknown, overwritten and special-selector
  contexts must still fail.
- Actual JUCE editor tests use the physical Inc component's state callback through
  LoaderSession and processBlock, with concurrent MIDI. They check all 32 patch
  advances at 48 kHz / 64, 256, 512 frames and 44.1/96 kHz / 256 frames. Durations
  are scaled by sample rate to preserve 50/150 ms physical click timing.
- Additional development stress exercises 1,800 repeated, alternating and seeded
  random clicks with and without MIDI; no Panic is used.
- Public Release and headless ASan/UBSan suites, original-firmware panel tests and
  historical ROM checkpoints remain separate checks. See
  `references/panel-responsiveness-0.0.21.json` for recorded results.

Run the focused actual-editor check with:

```sh
U110ShellTest --panel-midi-stress /absolute/path/to/roland_u110_u220_source
```

The installed AU is not replaced automatically. Logic user acceptance of the new
build remains outstanding. MIDI activity LED/LCD cosmetics remain planned after
this reliability step. Physical MIDI validation is still deferred; CoreMIDI
service availability is separate from the panel correction.
