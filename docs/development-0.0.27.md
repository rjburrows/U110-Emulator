# Version 0.0.27 development build

AU, VST3 and Standalone retain the playable native U-110 engine, patch bank,
six-part MIDI, panel/project state, native SysEx and optional six dry output
buses. The approved panel and menus are unchanged. This build includes the
service-test corrections documented in
[the firmware investigation](service-test-investigation.md): native selector
word stores consume the low lane, and disabled voice-0 table transfers may
retain a pitch step. Historical non-playback profiles remain unchanged.

The special modulation readback path now recognizes selectors 32/33 for native
word 3 only (`0x142c` request, `0x1404/5` data). The firmware's handlers use its
rate-direction bit to choose the next rising/falling segment. A complete written
rate/target pair is required. The request snapshots both bytes; later parameter
writes do not change an already requested readback. Regular requests replace the
special latch and use the unchanged LP implementation. Other special words,
out-of-range selectors, incomplete pairs and nonzero high selector bytes remain
strict. The synthetic CPU test checks isolation from voices 0/1, both lanes,
latch replacement and absence of new IRQs or voice activation.

This is a recovered control-path building block. It does **not** implement the
special modulation clock, elapsed-time envelope runtime, waveform/depth law,
completion interrupts or stereo mixing. No arbitrary timer/IRQ or generic host
chorus is substituted. Audible chorus/tremolo is still unfinished; Mix remains
dry dual mono. Independent outputs retain the 35 non-effect-profile restriction
and remain silent in unresolved effect profiles. Master affects Mix only; jack
normaling and calibrated analog filtering/clipping remain separate work.

PCM-card loading/integration remains deferred until suitable U-110 card images
exist. U-220 images are not integrated. User ROMs, manuals and patch captures
are excluded from the release. The bundle installer commands are provided for
manual use with the host closed; no automatic installation occurs.

Next fidelity work is the physical modulation clock and special-voice runtime,
then bounded arbitration of regular/special completion events, genuine
completion/readback cycles and measurable rate/depth/stereo audio.
The native service controls provide a repeatable reference without proving the
unimplemented waveforms. OS MIDI/hardware and human host acceptance remain
separate from software tests.

Validation: all 25 headless ASan/UBSan tests and all 27 release plug-in tests
pass. The new synthetic CPU case contains 33 special readback checks. Actual
AU/VST3 native audio/multitimbral/output routing, 1,918 processor multi-output
checks, 21,932 private processor/loader/editor checks (including panel stress),
13 part-edit scenarios/1,876 editor-project checks, virtual native SysEx tests,
service controls and historical ROM/import regressions pass. OS CoreMIDI routing
was skipped because the server is unavailable; software endpoints are tested.
