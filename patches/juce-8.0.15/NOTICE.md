# Private JUCE integration for U-110

Based on JUCE 8.0.15, copyright Raw Material Software Limited. The original
JUCE file headers and AGPLv3/commercial licensing notices remain in the prepared
files. This project uses the AGPLv3 option. Local additions and replacement
class bodies in this directory are distributed under the project's AGPL-3.0
license; the enclosing JUCE attribution and notices remain applicable.

`tools/prepare_midi.py` checks the normalized SHA-256 of the upstream files it patches,
then updates a private source copy under the build directory. It does not edit
the supplied checkout. The recipe and replacement sources are included in the
release's matching project source. Obtain stock JUCE 8.0.15 separately to rebuild.

Adapted 2026-12-14 from MIDI Vintage D-20 commit a4a6e66 (original changes 2026-11-22).

- Bound byte and UMP SysEx assembly to fixed 266-byte storage before copying.
- Stream legacy bytes to UMP using at most six pending bytes, forwarding F0
  and incomplete progress rather than accumulating a whole message first.
- Preserve real-time messages interleaved with SysEx, including System Reset.
- Reject malformed SysEx7 count, status and high-bit data before extraction.
- Forward native partial progress and explicit assembly errors to callbacks.
- Add per-input-client reset of pending assembly, synchronized with consumption.
- Apply a monotonic receive-time idle deadline. The adapter worker diagnoses
  idle partials even without a further native callback; assembly also rejects
  a timed-out continuation when it next receives data.

The U-110 uses its own 266-byte frame limit and closes and reopens direct
input on reset. Its independent wrappers adapt standalone state loading,
VST3 SysEx and macOS hosted mouse handling. See docs/upstream.md.
