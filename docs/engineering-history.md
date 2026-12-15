# Historical development notes

## Internal waves

Internal waves are placed at `0x000000`, `0x100000`, `0x200000`, and `0x300000`
in a 4 MiB address space. The intervening card windows have placeholder bytes only;
they do not model absent cards. The Stage 0 CPU cannot yet access the PCM device.

Keep ROMs and manuals external to this repository.

## Provenance and next checkpoint

The CPU and its notices were copied byte-for-byte from the current D-20 working
tree, including the existing timer/ADC changes. The baseline includes uncommitted
D-20 0.1.36 work over commit `fffdc99`; its archive is retained separately. No D-20 source was changed.

`references/d20-baseline.json` pins all 284 captured D-20 source files, the archive
hash, and the seven imported CPU/reference files. `tools/verify_pins.py` checks
the imported files and generated catalog/opcode guard without the original tree.

The original imports remain unchanged. The U-110 build compiles a generated
CPU derivative with an explicit ADC timing correction: 88 state times become
264 oscillator periods. Its patch and both hashes are recorded separately.
It also compiles a separately pinned opcode derivative correcting indexed MULUB's
discarded memory operand, and a no-progress return guard for stalled dispatches.
See `references/mcs96-indexed-multiply.json` and
`references/mcs96-no-progress-return.json`.

See [initial loader checkpoint](initial-loader.md),
[current engine analog-input checkpoint](stage1-analog.md),
[historical LCD checkpoint](stage1-lcd.md),
[historical PCM initialization checkpoint](stage1-pcm-initialization.md),
[historical banked-memory checkpoint](stage1-banked-memory.md),
[historical first Stage 1 checkpoint](stage1-boot-bus.md),
[historical Stage 0 evidence](stage0.md),
[hardware evidence](hardware-evidence.md), and
[third-party provenance](../THIRD_PARTY.md).

This independent project is not affiliated with Roland. The project license is
AGPL-3.0; retained third-party notices accompany their sources.
