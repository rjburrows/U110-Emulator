# Stage 1 Port 1 RMW checkpoint (0.0.11)

**Mapping correction in 0.0.14:** older references here to P1.0..3 as PCM-connected
pins are superseded. They are cartridge SENS inputs through HC04 inverters.
See [current card-sense/MIDI evidence](stage1-card-sense-midi.md). Historical
captures and checkpoints below are preserved rather than rewritten.

Historical 0.0.11 checkpoint, preserved by --stage1h. See the
[current output-controller/patch-display checkpoint](stage1-output-control.md).

The original firmware now completes its Port 1 ORB #0x10 operation at PC
0xB759. It stops at a later write of 1 to 0x1F08, PC 0xB72C, in the service-note
CS6 window. That write remains unsupported. Normal patch-screen boot, sustained
idle operation, interactive panel input, MIDI and sound remain incomplete.
The shared AU/VST3/Standalone loader now checks this later bounded checkpoint.

## Board evidence and read policy

The January 1989 service notes PDF p.13 connect CPU P1.0..P1.3 to the PCM
control interface. P1.4 (CPU pin 23) connects to ALL MUTE with R14's 33 kohm
pull-up; P1.5..P1.7 are unconnected. The output latch was already retained by
earlier stages. The new step supplies a restricted input path for that latch's
native read/modify/write operation, rather than a general PCM status port.

Intel's [8096BH architectural overview, section 10.2](https://bitsavers.trailing-edge.com/components/intel/_dataBooks/1990_Intel_16-Bit_Embedded_Controllers.pdf)
identifies Port 1 as quasi-bidirectional: internal weak pull-ups establish high
levels on unconnected pins, while writing zero drives low. Reads sense the pin,
so an external load can cause a written one to read as zero. RMW instructions
therefore require attention to the connected load. The imported core already
implements external pin levels ANDed with its live output latch; it is unchanged.

This profile retains the existing driven PCM-control levels for P1.0..3 and uses
the documented pull-ups for the unconnected upper bits. It does not infer any
return status from the sound chip. ALL MUTE is also connected to the analog
network. Rather than assigning its sensed voltage, the guard evaluates both
possible P1.4 levels after applying the live latch. It admits only immediate
byte AND/OR instructions targeting P1 whose complete resulting bytes match at
both levels. Equal results also give equal N/Z and cleared C/V in the inherited
opcode implementation; the other flags are unaffected by the input hypothesis.

At 0xB759, ORB #0x10 forces that bit high. Both hypotheses write 0xFF back to
P1, preserving all eight latch bits. When the latch already drives P1.4 low,
its pin read is low in both cases. Raw reads, register/indirect forms and
sensitivity to the unresolved bit stop at port1_unresolved_input. Earlier
--stage1g behavior still stops at port1 before supplying any input.

--mute-sense-low selects the alternate diagnostic input hypothesis; it does not
claim a measured ALL MUTE voltage. Both hypotheses produce identical native
traces and checkpoint state, including when crossed with both P2.4 levels.
The simulation does not model analog settling, transistor bias, audible mute
polarity, active PCM feedback or a general-purpose Port 1 external-input API.
No firmware instruction or pinned CPU source is modified.

## Native checkpoint

The admitted read and following write occur at tick 44,406,222. Port 1 now has
one admitted read and two total output writes, with final latch 0xFF. The firmware
then makes four more writes to already modeled PCM configuration ports. It stops
before the CS6 write after 1,676,624 instructions started and 44,414,883 completed
oscillator periods (about 3.70 seconds at 12 MHz). The final instruction is
incomplete; no effect of the 0x1F08 write is modeled.

PCM writes total 8457, with configuration latches [0, 33, 0]. Backup-RAM writes
total 14673. External-RAM writes remain 8192, panel reads 13 and wave-table reads
1560 with the same aggregate fingerprint. The previous wave-transfer inference
and timing limits are unchanged. The LCD remains at 43 commands/409 data writes
and 452 completions: it is blank after the native startup banner clear.

The complete device history through the previous boundary is unchanged. The
standard capture keeps the first 1000 instructions/device events separately.
--trace-limit 30000 captures all 27352 device events and only the first 30000
instructions, not a complete instruction trace. Returned ROM bytes stay external.

## Verification and next work

Public tests exhaustively check admission across all immediate masks and latch
values. Synthetic native firmware exercises admitted reads/writes, captures the
CPU's actual flags with PUSHF, and compares both input hypotheses. Tests also
cover raw/uncertain/non-immediate refusal, historical strict behavior, logging
invariance and unchanged firmware bytes. No Roland files are required.

The external-ROM regression preserves every historical capture through Stage 1g,
checks the admitted native read/write, crosses mute/P2.4 diagnostic levels, and
compares CPU/RAM/PCM/LCD state with quiet logging. Release, sanitizer core/worker,
private loader/processor and actual VST3/direct-AU results are recorded in
references/verification.json. Neither the original D20 tree nor installed Logic
bundles were changed. The approved 1440 x 148 faceplate and oversized LCD remain
unchanged; native DAW scanning/relaunch has not been retested.

The private sanitizer worker fixture initially exceeded its 15-second wait
while compilation was active. With the fixture unchanged, a retry after
compilation passed all 10 checks in 5.59 seconds. Both logs are retained; this
is not a new wall-time guarantee for ROM-folder access or startup.

Next trace the CS6 decode and 0x1F08 caller against the service-note wiring before
implementing that write's effects. Do not turn CS6 into generic writable RAM or
silently discard commands to reach a patch display.
