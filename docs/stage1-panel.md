# Stage 1 panel-input checkpoint (0.0.9)

Historical 0.0.9 checkpoint, preserved by `--stage1f`. See the
[current wave-table checkpoint](stage1-wave-read.md).

The original v2.03 firmware now passes its initial front-panel checks and stops
at its first unsupported PCM read: `0x1402`, PC `0x8167`. It has started 1,633,548
instructions and completed 43,461,672 oscillator periods (about 3.62 seconds).
This is elapsed emulated startup time, not a prediction of remaining development.
Normal patch display, interactive panel operation, MIDI and audio remain unfinished.

## Wiring and scope

January 1989 service notes PDF p.16 show six separate switches grounding
READ0 through READ5, respectively Part/Jump, Edit/Exit, left, right, Dec/Cancel,
and Inc/Enter. PDF p.13 shows these reaching IC8 pins 64 through 69 via CN3;
RA6 and RA5 (33 kohm arrays) pull the eight READ inputs up to +5 V. READ6/7
(pins 70/71) have pull-ups and no switches. They are not card-presence flags.
The two LED cathode wires cross the READ6/7 traces without junctions and continue
separately to IC5 through R21/R22. No LED feedback is substituted into these bits.

PDF p.6 identifies the switch-read window as 0x1300..0x13ff. Its gate block shows
READ0..7 buffered onto D0..7 and a separate A0/A1 2-to-4 SW SELECT decoder.
The six buttons are not an address-selected row matrix. The input model returns
all six physical switch levels with the unused high bits pulled up; with no
buttons held this is 0xff across that window. Writes remain unsupported. The
SW SELECT output decoder and external cartridge circuitry are outside this step.
This does not assert card presence or emulate card access.

PanelInputs provides six independently settable ideal switch levels for device
tests; the bounded startup probe uses an idle panel. Bounce, physical settling
and live UI-to-CPU input scheduling are unimplemented. The six GUI buttons stay
disabled: this one-shot loader does not retain a continuously executing CPU.
The approved 1440 x 148 faceplate and 340 x 98 LCD are unchanged.

## Native firmware evidence

Six reads at PC 0x4118 all read 0x1300 and receive 0xff, at ticks 42856833,
42977073, 43097313, 43217559, 43337787 and 43458030. The firmware performs
8192 external SRAM writes and 10959 backup RAM writes in total. These counts
and hashes establish the observed path, not power-off retention or factory patch
correctness. PCM writes rise from 623 to 633 using already modeled write ports;
no new PCM read/status value or completion event is supplied.

The LCD remains at 43 commands, 409 data writes and 452 completions. Its cleared
startup banner has not been replaced by a patch screen. The next boundary is an
unsupported sound-chip read, not evidence of completed boot or sound capability.

The standard capture logs only the first 1000 instructions/device events each.
`--trace-limit 20000` captures all 17945 device events, with only the first 20000
instructions. It is not a complete instruction trace. Both unconnected P2.4
levels and disabled logging produce the same checkpoint state. `--stage1e`
retains the old first-switch-read stop exactly, alongside all earlier profiles.

## Verification and next work

Public tests exercise all 64 button combinations across all 256 scan aliases,
decode boundaries, invalid buttons, a native CPU read/store, strict writes,
unknown I/O and quiet logging. Release/JUCE and ASan/UBSan core/worker checks
and external-ROM regressions are recorded in references/verification.json.
The new private-ROM checks preserve every pre-panel device event, scan count,
RAM/PCM/LCD state, and the strict PCM-read boundary. No firmware is patched;
ROMs/manuals and the original D20/JUCE trees remain external and read-only.

Next determine the meaning of PCM read 0x1402 from its native caller and sound
chip wiring/provenance. Implement its hardware semantics before allowing the
firmware to continue. Patch-screen boot and interactive operation each need
separate acceptance evidence. Installed Logic remains on 0.0.7; this step does
not replace that live host bundle.
