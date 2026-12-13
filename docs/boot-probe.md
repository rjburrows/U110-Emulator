# Firmware boot probe

```sh
build/u110_probe --rom-dir "/path/to/your/roms" --validate-only
build/u110_probe --rom-dir "/path/to/your/roms" --trace reset.jsonl
```

The boot probe remains conservative and exits 4 at its six-second cycle budget.
It is a development tool; product audio uses the bounded native firmware/LP engine.
The separate u110_midi_probe and --experimental-audio option preserve the earlier
live-machine research path. The latest CPU correction fixes its excessively long
release; native tuning/timing and host integration remain separate work. Earlier
historical captures are documented in [Stage 1k](stage1-card-sense-midi.md).

--stage1j preserves the 0.0.13 full-Port-1 stop; --stage1i preserves 0.0.12. Both
retain 72M defaults; older profiles retain 60M unless --cycles is explicit.

The ideal powered-board profile uses 3000 mV on ACH0 and a 5000 mV reference,
returning sample 614; ACH1..7 are grounded. `--battery-mv 0..5000` selects a
voltage diagnostic. Physical analog errors and power-off retention are not modeled.
The LCD retains its documented compatible profile and inferred gate behavior.

The PCM model supports exact observed write ports, selected parameter storage,
configuration latches and zero disable-mask writes in its default profile. It does not invent reads,
ready flags, playback or completion interrupts in that profile. Nonzero enable writes and other
unsupported accesses stop explicitly. Retained initialization data is evidence
for the next sound-chip work, not a functional PCM renderer.

Port 2's unconnected P2.4 input is not assumed to have a known hardware level.
The probe accepts only immediate AND/OR read-modify-write operations proven
independent of that level in both writable outputs and CPU Z/N flags; other
reads still stop. `--floating-p24-high` repeats the current profile using the
other level. The private-ROM regression requires identical bounded execution/device
traces, RAM hashes and register hashes at both levels.

Use `--cycles`, `--instructions`, and `--trace-limit` to bound a run. Truncating the
instruction log does not stop execution; the final summary always reports whether
events were omitted. Device events have a separate budget of the same size, and
the final latch state/counters remain available even when logging is disabled.
Execution budgets stop separately. An instruction can finish
past the requested oscillator budget. Output to a file is buffered with an upper
bound of one million instruction events plus one million device events; use the
default 1,000 per kind for routine probes.

The default cycle budget is 72,000,000 oscillator periods (six seconds at 12 MHz),
with a five-million-instruction limit. Older profiles through Stage 1h retain
60,000,000 periods. Use `--trace-limit` to expand the bounded device log; always
check the final truncation flags. `--lcd-no-completion-irq` runs the negative control, which leaves
the display blank and exhausts its budget.

Exit codes: 0 validation/help, 1 input or output error, 2 invalid arguments,
3 unmodeled hardware, 4 execution budget, 5 unsupported opcode/CPU fault.
