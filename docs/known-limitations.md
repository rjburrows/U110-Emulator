# Experimental test build limits

- The universal macOS build was tested on Apple Silicon. Execution on Intel Macs, Windows compatibility,
  Apple notarisation and broad DAW coverage have not been established.
- The 35 dry modes support independent outputs. The 15 effects modes use Mix.
  Audible chorus and tremolo, physical output jacks and full hardware timing
  remain unverified or incomplete. Service diagnostics cannot verify analogue sound.
- All [19 supported libraries](pcm-card-inventory.md) passed a sample playback
  check in software. Individual tones and physical card behaviour still need
  verification. Missing external files can affect recall.
- Logic Pro users should route recorded SysEx through [IAC](midi-and-sysex.md).
  Select a single input route. Direct input accepts up to 266 bytes per frame
  including F0 and F7. After five seconds without progress, stop the sender,
  choose **Reset input** and replay the complete transfer. A full bank consists
  of multiple frames. Completion does not confirm firmware acceptance.
- Physical MIDI exchange and exact hardware behaviour still need testing.
  CPU use varies with voices, sample rate, output layout and host load.
  Back up important patches and test saved projects on copies.

See [validation evidence](release-readiness.md) and [reporting guidance](../CONTRIBUTING.md).
