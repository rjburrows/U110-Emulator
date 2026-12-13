# Part editing and allocation — 0.0.23 preview

The original firmware implements part editing through the six hardware controls.
This milestone validates custom edits and fixes two emulator behaviors exposed
by the audit: native word writes overwriting the LED latch, and All Notes Off
requesting a global restart after only 64 tracked note releases. It adds no host
imitation of firmware menus, patch structure or voice allocator.

## Editing with the panel

Use EDIT, select PATCH, enter PART and choose BAS, LEVL, PIT or LFO. BAS contains
tone, voice-group assignment, receive channel and key range; LEVL contains part
level and envelope settings; PIT contains pitch settings. Press PART to select a
part with the cursor arrows: the red PART lens lights. Press PART again to return
the arrows to parameter selection. DEC/INC change the selected value. EDIT backs
out through the menus; its red lens stays lit until Play mode returns.

Temporary edits survive schema-4 project save/reopen. To retain edits when recalling
another hardware patch, use PATCH → WRT, set MEM.PROTECT OFF, then WRITE and
confirm the destination. Selecting another patch otherwise discards temporary
edits as the original firmware does. The audit changes only its own in-memory
fixtures; it never modifies original ROMs, the installed plug-in or user files.

## Native LED word-write correction

The original firmware's LED store at PC 0x6BDA writes a word. During editing its
low byte is 0xFD, correctly requesting EDIT on, and its upper byte is 0xFF.
The inherited CPU bridge decomposed this into two byte callbacks at 0x1200 and
0x1201. The old mirrored latch accepted both, so its final state immediately
became both-off. The 0.0.22 synthetic rendering tests established the right colours
and lens positions but did not catch this original-firmware bus-width fault.

A fifth separately pinned CPU derivative supplies an optional external word-write
callback. The native board uses the low data lane for IC5's wired D0/D1 inputs,
and preserves the existing two byte lanes for other devices/SRAM. Historical
non-playback callers retain the original byte-callback fallback. Byte-store decode,
LED polarity, switch wiring, firmware and the seven imported CPU files remain
unchanged. This is a scoped native LED transaction correction, not generalized
BUSHWIDTH or electrical bus timing emulation. Generated source/header hashes and
the isolated patch are in `references/mcs96-word-bus.json`.

The regression first failed on a synthetic word store and now passes. Genuine
firmware enters Edit with EDIT on, toggles PART selection with PART on/off, and
turns both off on returning to Play. The actual editor test checks those native
states and the red pixels, not just a fabricated lamp fixture.

## Allocation and All Notes Off

Keep the firmware's output-mode/voice-group allocation. The device does not gain
a new host-side dynamic reserve control. The current audit uses mode 8's separate
groups for a custom split, mode 22's native pool, and factory multis for controller
isolation. Physical routing to independent AU/VST3 buses remains the next output
stage; the current audio path is still dry dual mono on the mix pair.

The bounded All Notes Off compensation now covers up to 128 tracked releases on
one MIDI channel. This prevents a normal full-keyboard/100-event test from taking
the former global-reboot fallback and cutting another part. Larger unmatched
retrigger floods retain that safety fallback. This budget is a callback-work
bound, not a new polyphony specification; native voice 0 remains reserved and
the firmware allocates the other 31 selectors. Queue/UART loss and unsupported
operations still stop safely. No automatic hidden Panic is added.

## Acceptance

`u110_part_editing_probe ROM_FOLDER` runs 13 original-firmware scenarios:

- Changed receive channel, including silence on the old channel and cold restore.
- Custom key-range endpoints and notes immediately outside the range.
- Same-channel layer versus disabled part, checked by actual voice-start counts.
- Custom split across adjacent keys, temporary restore and written-patch recall.
- Tone change with different partial allocation, part-level attenuation, selection
  of all six parts and activation/rechanneling of part six.
- Coarse pitch checked on rendered audio: approximately 261.36 to 130.68 Hz for an
  octave down. Checking only chip step words is insufficient across sample zones.
- Slower attack and release edits; the C4 release case changes from approximately
  0.5 s to 12.2 s in this software profile (100 ms tail observation increments).
- 100-note varied/repeated-key stealing and balanced note-off, with exact final
  silence and reserved voice 0 untouched.
- All Notes Off after 100 varied/repeated notes while another part continues.

The actual JUCE processor additionally round-trips a custom split through project
state, verifies its firmware-generated patch dump, plays both split boundaries,
and selects part six through real editor button callbacks. Release and headless
ASan/UBSan checks, the older five-multi/controller audit, historical checkpoints,
and AU/VST3 wrapper tests remain separate acceptance evidence. Exact logs/results
are recorded in `references/part-editing-0.0.23.json`.

This is representative part-editing/allocation acceptance, not exhaustive coverage
of all 50 output modes, tone/key/velocity combinations, LFO/aftertouch settings,
or physical timing. The fixed-group matrix, chorus/tremolo and independent output
routing require the next milestone. New Logic acceptance and physical MIDI tests
remain outstanding. No bundle is installed automatically.

## Reference

[Roland U-110 Owner's Manual](https://cdn.roland.com/assets/media/pdf/U-110_OM.pdf),
printed pp. 5, 28–31 and 55–63, was checked alongside the supplied service-note
schematics and original firmware. It supports part/cursor operation, group-based
allocation and parameter direction/ranges. No manual pages or patch charts are
included in releases; reference hashes/page locations are recorded separately.
