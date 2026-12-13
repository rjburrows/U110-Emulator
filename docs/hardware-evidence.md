# Hardware evidence (Stage 0 baseline)

The table below preserves the original Stage 0 map. Current additions and the
next unsupported access are documented in `stage1-boot-bus.md`.

Primary local source: Roland U-110 Service Notes, January 1989, PDF supplied in
the user's `roland_u110_u220_source` folder. Its exact SHA-256 and external path
are in `references/service-notes.json`. The original PDF stays external.

Printed p. 4 (PDF page 4) identifies the 8097BH CPU and M60012-0141FP I/O gate
array. The latter exposes ROM, backup-memory and external-memory selects, LCD
signals, switch-read and LED signals, and BANK SELECT. Printed p. 6 (PDF page 6),
Circuit Descriptions and Fig. 1-(a)/(b), establishes the CPU-visible windows below.
These pages were rendered and visually inspected; these are diagram readings,
not an OCR transcription or measured hardware traces.

| Address | Service-note decode | Stage 0 treatment |
| --- | --- | --- |
| 0000-0FFF | CS7 program memory | Program ROM bytes; CPU register accesses remain inside imported core |
| 1000-107F | CS1 | Stop on first access |
| 1080-10FF | CS2 | Stop on first access |
| 1100-11FF | LCD select | Stop on first access |
| 1200-12FF | LED select | Stop on first access |
| 1300-13FF | Switch scan | Stop on first access |
| 1400-1BFF | CS3 | Stop on first access |
| 1C00-1DFF | CS4 | Stop on first access |
| 1E00-1EFF | CS5 | Stop on first access |
| 1F00-1FFF | CS6 | Stop on first access |
| 2000-20FF | CS7 program memory | Program ROM bytes |
| 2100-3FFF | CS8 backup memory | Zero-initialized diagnostic RAM, not a factory-state claim |
| 4000-DFFF | CS7 program memory | Program ROM bytes |
| E000-FFFF | Program at BANK SELECT=1; CS9 external at 0 | Initial program selection only; all firmware CPU-port writes/reads stop |

The upper-window selection is a reset-probe assumption. BANK SELECT wiring,
power-up levels, LCD bus protocol, mirror behavior, RAM backing arrangement and
timed device side effects must be resolved from the full schematics and firmware
before promoting this to the Stage 1 bus. The strict real-ROM run stops at its
first LED access before any such bank change. No blanket RAM model is installed
over the I/O range.

Secondary source used during the initial review:

- [MAME U-series driver](https://github.com/mamedev/mame/blob/master/src/mame/roland/roland_u20.cpp)
  corroborates ROM identities, alternating internal/card wave-ROM windows and
  the CPU map. This review used the retrieved master version, not a pinned MAME
  checkout. No MAME driver code was copied into this project. The imported CPU
  has its own exact D-20 file hashes and upstream provenance.

The reset entry `0x2080` and instruction cycle accounting come from the inherited
CPU. Their presence here is not independent validation of that CPU's fidelity.
Record unmodeled devices and incorrect assumptions explicitly as boot progresses.
