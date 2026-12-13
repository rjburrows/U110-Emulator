# U-110 SysEx patch files — 0.0.20

AU, VST3 and Standalone now have **Import .syx**, **Export patch** and
**Export bank** controls in the utility strip. The native-only engine, approved
rack geometry and D20 LCD drawing metrics are retained.

## Use

1. Load your external U-110 ROM folder and wait for U-110 ready.
2. In the original panel menus, set SETUP → MIDI → EXCLUSIVE to ON. The factory
   setting already permits transfers. File operations discover the instance's
   current control channel; imported file device IDs are normalized to it.
3. **Export patch** saves the current temporary patch, including unsaved edits.
   **Export bank** saves the 64 stored patches; write edits to a slot first if
   you want them included in a bank export. Choose a new `.syx` filename;
   existing files are not overwritten.
4. **Import .syx** accepts one temporary patch or complete stored-patch pairs,
   including a full 64-patch bank. Stored-patch imports require Memory Protect
   OFF: PATCH → WRT → MEM.PROTECT, Enter, then Dec to OFF. Exit to Play.
5. A temporary import is ready to play and appears as TEMP. After a stored-bank
   import, select a patch to recall its changed contents. Successful imports
   restart the native engine and release previous playing notes. Project state
   retains imported RAM through the existing schema-4 mechanism.

All files are raw U-110 DT1 `.syx` messages, not Standard MIDI Files. Setup dumps,
program-change maps, individual-parameter messages, request/handshake files and
other synth models are outside this milestone. Card references do not add card
playback; the U-220 expansion images remain reserved for the later U-220 project.

## Validation and transaction boundaries

The parser validates the Roland/U-110 identity, device range, seven-bit bytes,
address/data checksum, complete block lengths, nibble encoding, duplicate blocks,
address ranges and complete two-block patches. It accepts stored-patch subsets
without requiring an entire bank. Temporary and stored patches cannot be mixed.
File size is limited to 64 KiB and packet count to 128. Interleaved MIDI real-time
bytes F8–FE are ignored during file parsing; they are not sent to firmware.

Export boots an offline candidate from a consistent RAM snapshot and asks the
original firmware to produce the dump. Import first validates the entire file,
then sends DT1 messages into another candidate through the existing UART cable
model. It respects firmware Exclusive/Memory Protect settings. After import it
requests a fresh dump and compares every imported payload block before preparing
and publishing a replacement engine. It does not write guessed patch RAM offsets
or patch firmware. A failed import leaves the active bank and engine in place.

File access, parsing, candidate boot, MIDI transfer, verification, encoding and
engine destruction run on the loader worker. Export leaves the running engine
in place. Audio continues during preparation; a successful import takes effect
at a callback boundary. Obsolete jobs cannot publish a stale engine or create an
export after a newer load request. Panic remains effective alongside file work.
The display now follows the RAM/engine generation, so an export or failed import
cannot stop live LCD updates merely by advancing the request counter.

## Protocol evidence and scope

The original firmware produces two 138-byte DT1 packets for a temporary patch,
276 bytes total. A complete bank is 128 such packets, 17,664 bytes total.
Each packet carries 128 nibble values. Temporary addresses are 01 01 00 and
01 02 00; the stored bank uses 02 00 00 through 02 7F 00. These sizes and payload
round trips are checked against original-ROM execution, not fabricated fixtures.

Primary documentation: Roland U-110 owner's manual, printed MIDI implementation
pages 88–91, obtained from [Roland](https://cdn.roland.com/assets/media/pdf/U-110_OM.pdf).
The manual is external and is not included in the release. Implementation tests
also exercise complete firmware-generated temporary/stored exports, protected
bank rejection, edited patch import, cold restore and byte-for-byte read-back.
Public tests use synthetic messages and require no Roland ROMs. Worker tests
cover continued callbacks, failed imports, existing-file protection, Panic and
superseded exports. Processor tests cover imported patch project restoration.

This is **file import/export**, not live hardware send/receive or host MIDI SysEx
streaming. The imported CPU's fixed 9600-tick transmit timer remains unchanged;
byte payloads are validated, but wire timing is not. Real device transfer, MIDI
port selection, pacing/progress/cancel and physical-device round trips are next.
Effects/stereo routing, broader part editing and Config zoom remain separate work.
No ROMs, captured patch files, manuals, RAM dumps or rendered audio are shipped.
