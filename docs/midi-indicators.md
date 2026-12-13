# Panel and MIDI indicators — 0.0.22 preview

0.0.23 corrects a subsequently demonstrated native word-write fault that immediately
overwrote the real LED state with the upper lane. Both indicators now pass actual
firmware and editor-operation checks. The colour/position and activity-overlay
behavior described here are retained. See [the correction](part-editing-and-allocation.md).

## Wiring review

The supplied January 1989 U-110 Service Notes parts list (PDF/printed p.3)
identifies SLR55VC3F as red, for PART/EDIT, and SLB-15MW3F as green, for MIDI
MESSAGE. The main-board diagram (PDF p.13) shows IC5 HC74, whose Q outputs
reach the switch-board LEDs through R21/R22 (220 ohms). PDF p.16, printed p.14,
identifies switch-board D1 as PART/JUMP and D2 as EDIT/EXIT, with common anodes
at +5 V. Existing active-low D0/D1 latch interpretation is retained; the READ
switch inputs remain separate. There are two button LEDs, not six.

Per the user's layout preference, the six caps now use the read-only D20
reference's 50 x 24 format, bevel, hover/press treatment and centred top lens.
Only PART and EDIT have lenses, coloured red. Their state comes solely from
firmware LED writes; clicking a button or entering an arbitrary edit page does
not manufacture an LED state. This follows the U-110 wiring while using the
requested D20 placement. See `references/midi-indicators-0.0.22.json` for source
hashes; neither the external manual nor the D20 working tree is changed.

## Inbound feedback

The green MIDI MESSAGE lens occupies the right-hand panel area. Four card slots
are narrowed/aligned to make room; the approved 1440 x 148 rack, oversized LCD
and D20 font metrics remain unchanged. All external MIDI messages delivered by
the host/Standalone MIDI stream flash it, including unassigned channels, system
common, realtime and SysEx. The selected utility input also reports activity
while Receive/Request has it open, before filtering incoming messages. This
utility remains a SysEx transport; observing channel traffic there does not
turn it into an additional performance input. It does not monitor closed ports.
Partial SysEx callbacks refresh global activity. Audition flashes the global
indicator on accepted presses and on the timed release. Repeated presses send
note-off before note-on and restart the half-second timer. Panel actions,
firmware-generated exports and outgoing hardware dumps do not flash it.

On the normal patch display, each displayed receive-channel number briefly
becomes `*` for incoming channel data, including controllers and note-off. Slots
follow their displayed assignments, including duplicates; they are not assumed
to equal part indexes. The normal firmware row uses six slots: channels 1–9
have CGRAM 7 separator plus one digit; channels 10–16 use CGRAM 3 for the
separator/tens cell plus the ones digit. A flash replaces the whole two-cell
representation with the plain bar plus `*`. The native Multi-Set1 row confirms
the channel-10 representation. Unknown formats, inactive-part `*` markers and
firmware edit pages remain untouched. LCD RAM, CGRAM and patch data are not
modified; expiry restores the current firmware display exactly.

Callback work consists of lock-free atomic counters, with no allocation, locks,
clock calls or queue changes. Independent host and utility producers can update
the counters concurrently. The editor polls at 30 Hz and holds newly observed
global/channel activity for 120 ms, refreshed by new traffic. Visible onset may
lag by one UI tick. Counter snapshots are transient and not serialized. Opening
an editor starts from the current counters, so old traffic is not replayed.

## Verification and remaining limits

Public tests cover all channel message types, system-only global activity,
expiry, concurrent producers, reassigned/duplicate channels, 10/16 rendering,
unknown formats and edit-page preservation. Actual rendered pixel tests verify
red active-low PART/EDIT lenses, green global activity and exact restoration.
Actual processor/editor tests verify host messages reach the UI timer and that
the lamp expires even while audio callbacks are stopped. Virtual-port transport
tests verify selected-input activity before filtering and no outgoing-dump flash.
The prior actual-editor panel/MIDI lockup stress remains in the full regression.

The indicator-state PNG deliberately exercises both firmware latch states and
MIDI feedback with a synthetic display fixture; it is not a claim that both red
LEDs are normally on together. Idle/native editor PNGs use original firmware.
No physical U-110 or new Logic session is validated. CoreMIDI routing remains
skipped with -10833 in this environment. No effects, extra output buses or PCM
cards are added. See the reference JSON and logs for exact acceptance scope.
