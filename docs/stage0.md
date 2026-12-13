# Stage 0 checkpoint

## Implemented

- Separate C++17/CMake project with a host-independent diagnostic probe.
- Verified snapshot of the current D-20 source, its HEAD, working-tree patch and
  all tracked/nonignored untracked source files; hash-pinned CPU import.
- SHA-256 ROM-role identification, bounded reads and explicit error paths.
- Four internal wave-ROM placements with reserved card windows.
- Original-reset execution without firmware patches, using the existing MCS-96
  interpreter. CPU registers/timers use that interpreter; board I/O is strict.
- Bounded JSONL instruction trace and stop record; no audio or GUI dependency.
- Unsupported decoder-dispatch guard, preserving the vendored CPU byte-for-byte.
- Public synthetic tests and a separate optional private-ROM regression.

## Evidence

`references/rom-validation.jsonl` records five matched ROMs.
`references/reset-trace.jsonl` records the first original-ROM run; a second run
was byte-identical. `references/reset-result.json` records the comparison result.

The original reset path starts at `0x2080` and first stops at instruction `0x4373`
attempting to write `0xFF` to `0x1200`, the service-note LED window. Seven
instructions have started and 102 oscillator periods have completed. The final
write instruction is interrupted before completing, so the stop tick is the
inherited interpreter's boundary, not a measured hardware write timestamp.

The program has no MIDI input or sound renderer. No firmware ready screen,
factory initialization, persistent patch state, voice allocation or sound has
been validated. Successful Stage 0 proves reproducible loading and initial
execution only.

## Next: Stage 1 boot bus

1. Trace the `0x1200` LED write against the panel schematic; implement only its
   established latch/decode semantics and record the next unsupported access.
2. Resolve BANK SELECT and external-RAM backing from schematics and port writes.
3. Model the LCD interface, busy behavior and switch scan from their wiring.
4. Resolve battery/ADC input and firmware initialization behavior. Keep cold,
   retained-RAM and battery-failure cases distinct.
5. Add required timer/interrupt/device behavior as reached by original firmware;
   do not patch instructions or return invented ready/status values to pass boot.
6. Accept Stage 1 only when the normal LCD screen and repeated panel operations
   work and retained RAM survives a verified warm restart.

Stage 2 will connect original MIDI UART reception and PCM register access. A
first dry voice follows that work. The present scope does not establish a release
date for playable synthesis or effects fidelity.
