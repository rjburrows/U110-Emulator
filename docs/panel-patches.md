# Native panel and internal patches — 0.0.17

From 0.0.19, choosing the external ROM folder loads native U-110 automatically.
The engine selector and MVP are removed. The six hardware buttons are active
when the engine is ready. Config zoom and card slots remain pending.

## Use

- Inc and Dec recall the next and previous internal patch in Play mode.
- Edit opens Select Mode. Left/Right select SETUP, PATCH or UTIL; Enter chooses.
- Under PATCH, choose COMMON or PART for firmware parameters, or WRT to write.
  Edit/Exit backs out, and Dec/Cancel and Inc/Enter retain the hardware meanings.
- To write an edit: PATCH → WRT → MEM.PROTECT, set OFF with Dec; return to WRT,
  move to WRITE and press Enter to confirm the destination, then Enter to write.
  The firmware displays Write Complete. Exit to Play when finished.
- The factory global control channel is MIDI 16. Program Change values 0–63 recall
  patches 1–64. Play channels follow the selected patch; the factory multis use
  several channels. Drum patches 49–51 have a useful test hit on MIDI key 36.

The original firmware implements the menus, patch data, memory protection and
write operation. No host imitation of the menu tree or firmware patch is used.
The original waves are read through reserved PCM voice 0; active other voices
may continue sounding, while active voice 0 remains a rejected transfer case.

## State and callback boundaries

Schema 4 saves folder, backend, master trim and both physical 8 KiB SRAM chips.
The standard Base64 RAM payload has an SHA-256 integrity check and exact-size
validation. It contains user-authorized patch/settings state, not program or
wave ROMs, CPU registers or running voices. Schemas 1/2/3 remain supported.
Unsaved edits restart as a TEMP patch; written edits return in their saved slot.
Panic and Reload preserve the bank. Wait for Ready after loading state.

The audio callback receives atomic switch-down and release-pulse bits; each
press lasts at least 80 ms for firmware debounce. It publishes fixed-size LCD,
CGRAM, LED and RAM snapshots through a three-slot mailbox. Readers claim slots
with lock-free atomics; the callback never waits for a reader. Cold boot,
validation, hashing, encoding and engine destruction remain off the callback.
RAM generations prevent a stale engine snapshot overriding a newly restored bank.

## Acceptance and limits

Public tests cover switch levels, both RAM chips, mailbox consistency under two
readers, reserved-voice transfer guards and all six GUI switch mappings. Private
original-ROM tests cover Inc/Dec, menu navigation, editing, temporary restore,
memory protection, write, cold restore, processor state and mode changes.
The factory audit recalls all 64 programs through MIDI channel 16 and checks
sound plus complete voice release. Fantasy takes 17 seconds to finish releasing;
the native plug-in reports a conservative 60-second tail.

This is internal patch and panel support, not complete hardware fidelity. The
output remains dry dual mono; effects, PCM cards, physical output routing, SysEx
and Config zoom are pending. The pilot's channel-1 CC7 host trim was removed in 0.0.18: CC7 now reaches
firmware on all channels. See [six-part acceptance](six-part-playback.md) for
individual/simultaneous factory-multi playback and controller isolation.
All channel voice MIDI messages now reach firmware; broader custom routing and
allocation stress remain separate checks. The JUCE program API still exposes
one program; use the native panel or MIDI control channel to select the bank.

Native rendering remains bounded at 512 instructions per host sample. ROMs stay
external, original imports stay pinned, and existing boot/MIDI goldens are retained.
The 0.0.15 AU was user-confirmed in Logic. Automated new wrapper checks do not
replace testing this release in the user's DAW; no bundles are installed by us.

### ROM Play cursor and retained-state recovery

The native four-demo list is at EDIT > UTIL > ROM PLY. On v2.03, moving
beyond I-04 queries a demo header in each empty PCM socket at logical
addresses `0x0837c0`, `0x1837c0`, `0x2837c0` and `0x3837c0`. The CPU
reads through `0x1402` at PC `0x7b51`. The earlier strict card boundary
halted this read and also halted Warm boot from the resulting RAM.

The native disabled-voice-zero table read now supplies a no-header byte
only at those offsets, at the observed instruction, and with every slot
empty. The original firmware wraps the cursor to I-01. The 0xff byte is
an absence model for the header check. Card data and playback remain
strict, and historical non-playback profiles keep their behavior.
