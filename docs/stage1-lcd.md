# Stage 1 LCD checkpoint (0.0.5)

Historical checkpoint, preserved by `--stage1d`. See [current analog-input work](stage1-analog.md).

The original U-110 v2.03 firmware now writes its two-line startup banner and
uploads four custom glyphs. The next unsupported operation is an ADC conversion
on channel 0 at PC `0x44D7`. Stage 1 remains incomplete: there is no normal patch
screen, front-panel navigation, MIDI reception, PCM playback or product interface.

## Wiring and controller profile

The supplied January 1989 service notes, PDF p.6 Fig.1-(a), show LCD command/status
at `0x1100` and A1 selecting the data register at `0x1102`. The M60012 gate maps
LCD D7 (busy) onto **CPU D0**. Status therefore returns 1 while busy and 0 when
ready; it does not return the full LCD address-counter byte. PDF p.13 shows
IC8 LCD INT pin 79 wired to CPU IC3 HSI.0 pin 24. The existing CPU helper named
`keyboardInterrupt()` sets precisely HSI.0; the imported CPU was not modified.

The module is labeled DM033Z-5BL7L. Its internal controller and oscillator have
not been identified or measured. This checkpoint uses an explicit **compatible
8-bit, 5x8 character LCD profile**, with 80 DDRAM bytes and 64 CGRAM rows. Normal
operations take 37 microseconds (444 CPU oscillator periods at 12 MHz); clear and
home take 1.52 milliseconds (18,240 periods). These are compatible profile values
from the [Hitachi HD44780U instruction table](https://www.sparkfun.com/datasheets/LCD/HD44780.pdf),
PDF p.23, at its specified 270 kHz oscillator. They are not measurements of this
Roland module and do not establish hardware-accurate timing.

An accepted command/data write makes the controller busy. At its deadline, the
board model requests HSI.0 once, delivered at the next CPU instruction boundary.
Treating the gate's LCD INT as a busy-completion edge is an **inference** from
its wiring and the original firmware's LCD interrupt queue. The exact gate pulse
shape/polarity and physical LCD oscillator remain unverified. The native HSI.0
vector at `0x2008` points to the firmware's LCD handler; that handler drains its
own queue by writing command/data ports. Masking, pending-bit clearing, interrupt
entry and return all run through the unchanged CPU and firmware.

There are no periodic fabricated ready interrupts, skipped delay loops or ROM
patches. Each of the 353 observed completion requests corresponds to one accepted
LCD operation after its busy deadline. Early initialization completions can be
masked and cleared by the original firmware. The initialization command prefix
is four writes of `38`, followed by `08 01 06 0C 80`.

## Supported and deliberately bounded behavior

The controller implements function set, clear/home, entry mode, display/cursor
control, cursor/display shifts, DDRAM/CGRAM addressing and data writes, including
address wraps and five-bit CGRAM masking. Contents remain unknown until written
or explicitly cleared. The JSON summary includes visible raw character codes,
known CGRAM rows, state hashes, busy deadlines and completion counters.

Busy writes fail explicitly. Four-bit mode, single-line 5x10 mode, unsupported
addresses, reads from the data port and other I/O aliases remain unsupported.
Status reads before the first accepted function set also stop. The original boot
path does not poll status; its status-read count is zero. Busy polling is covered
by synthetic tests. No exact CGROM/font appearance is claimed.

## Reproducible firmware result

After 997,665 instructions started and 26,677,002 oscillator periods completed
(about 2.22 seconds), the firmware requests ADC channel 0 and stops before that
conversion completes. The visible rows are:

```text
PCM Sound Module
  Roland U-110
```

The `U`, dash, `1` and `0` on the second line are firmware-uploaded custom glyphs;
its raw codes are `20 20 52 6F 6C 61 6E 64 20 00 01 02 02 03 20 20`.
The firmware makes 40 LCD command writes and 313 data writes, completes all 353
operations, uploads 32 known CGRAM rows, and leaves no pending completion edge.
It retains the same 623 PCM initialization writes as 0.0.4. External SRAM is
still unaccessed on this boot path; synthetic tests exercise its mapping.

The default budgets are now 60 million oscillator periods (five seconds) and
five million instructions, allowing the native timed startup animation to run.
Execution and logging remain independently bounded. The default log keeps the
first 1,000 instructions and first 1,000 device events. The device capture with
`--trace-limit 5000` contains all 1,334 device events and only the first 5,000
instructions; it is explicitly not a full instruction trace.

## Verification and evidence

Five public CTest suites run without Roland files, including native CPU/HSI.0
interrupt delivery and a negative control. Release and ASan/UBSan builds also run
the separate private-ROM regression. It checks the banner and every known glyph
row, all 353 write/deadline/interrupt pairings, repeatability, both floating P2.4
levels, disabled logging and byte-identical historical profiles through 0.0.4.

`--lcd-no-completion-irq` is a diagnostic negative control. With identical default
execution budgets it reaches only nine initialization commands, zero data writes
and a blank display; it exhausts its cycle budget with nine unconsumed completion
edges. This checks that the observed banner depends on native interrupt-driven
LCD queue processing. It does not prove physical interrupt timing.

Evidence: `references/stage1d-reset-trace.jsonl`, `stage1d-device-trace.jsonl`,
`stage1d-no-irq.jsonl`, `lcd-startup-summary.json` and `verification.json`.
Historical `--stage1c` preserves the first-LCD-command checkpoint.

The next step is to trace ADC channel 0's power/battery sensing circuit and model
its electrical input and conversion behavior. Normal boot, patch retention,
front-panel input and sound remain separate acceptance milestones. AU, VST3 and
Standalone remain the eventual JUCE product targets.
