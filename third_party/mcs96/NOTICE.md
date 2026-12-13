# Di-111 native MCS-96 interpreter

These five files were initially imported verbatim from luginf/Di-111-synth, commit
`72cb03e29a58181327355dd5d50b40a0b67f0bc8`, directory `plugin/Source/native`.
The Di-111 project license is GNU AGPL v3. See the repository's
[LICENSE](../../LICENSE) and [the upstream license and credits](https://github.com/luginf/Di-111-synth/tree/72cb03e29a58181327355dd5d50b40a0b67f0bc8).

The CPU port and generated opcode tables derive from MAME's
MCS-96/i8x9x sources and generator. The original files are marked
BSD-3-Clause and credit Olivier Galibert. The original license is retained
in [MAME-BSD-3-Clause.txt](MAME-BSD-3-Clause.txt).

Original import Git blob IDs (before local changes):

- `mcs96_cpu.cpp` · `ab97e9b1e0d15a623d9e1f265b6cf61ba2378a90`
- `mcs96_cpu.h` · `ef9c900dc3566f6da1feba1f2c5e0182968dfda5`
- `mcs96_exec.hxx` · `5f3432c3fce7027089957d7864fecab3cdcc3ba5`
- `mcs96ops.hxx` · `ccf55cf9a1ca4a9d824fd475949fbe8f88aaeffc`
- `mcs96ops_decls.hxx` · `4b2e4369dbd47e4d21afd3c2ba3238a7a9415807`


## Local D-20 peripheral changes

`mcs96_cpu.cpp` and `.h` now implement Timer 1 overflow scheduling, IOS1.5
status, the IOC1.2 interrupt gate, and reset-relative Timer 1 phase. This
repairs a peripheral omission in the imported D-110 port. The three generated
opcode/decoder files remain byte-for-byte unchanged; no instruction encoding
or opcode implementation was modified. See
[the Timer 1 mapping and tests](../../docs/boot-timer1-mapping.md).

The ADC now also accepts an optional ten-bit analogue-input callback,
restoring the source MAME core's input hook. Unbound input remains zero;
result alignment, busy/channel metadata, completion deadline and interrupt
path are retained. The D-20 bus supplies internal battery voltage on ACH4.
See [panel/battery evidence and tests](../../docs/panel-and-battery-mapping.md).
