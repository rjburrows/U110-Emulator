> Historical offline-candidate utility (0.0.21–23). The 0.0.24 product now uses
> [live firmware routes](d20-menus-native-sysex.md); these external job controls
> are no longer exposed. Keep this document as provenance for the retained tests.

# Live MIDI / SysEx — 0.0.21 development preview

Open **MIDI / SysEx...** to select dedicated input/output ports (initially None),
current patch or stored bank, and hardware control channel 1–16 (default 16).
Send prepares a firmware-generated dump; Receive waits for incoming DT1 packets;
Request arms reception before sending RQ1. Refresh updates port choices. Cancel
or closing the dialog stops the remaining transfer. Port choices are not saved
in project state and the utility never automatically connects or sends.

Enable SETUP MIDI EXCLUSIVE on the receiving instrument. Stored-bank reception
requires Memory Protect OFF. All 128 stored-patch blocks must arrive before a
bank is applied. Checksum/model/device/range/duplicate/size errors reject the
candidate. Original firmware applies and verifies the complete candidate before
engine handoff; failed or cancelled candidates preserve the active bank. Successful
import restarts playback and releases held notes. Already sent hardware writes
cannot be undone by Cancel.

The processor owns a separate worker. A bounded input FIFO holds 128 messages of
at most 266 bytes; overflow or oversize aborts rather than silently dropping data.
Outgoing messages use 320 microseconds per byte plus a conservative 120 ms gap,
following the read-only D20 reference. This gap is not a U-110 hardware measurement.
Timeouts are 60 seconds for the first packet, 10 seconds between packets, 120
seconds overall, and 120 seconds for candidate preparation/verification.

The fourth separately pinned CPU derivative corrects whole-byte transmit timing
to 3840 oscillator ticks only for observed mode 1 / baud 0x8005. Other profiles
retain the inherited fallback; bit-level UART timing remains unmeasured.
Host processBlock MIDI SysEx streaming, setup/map dumps, individual parameter
transfers and arbitrary message relay are outside this utility's scope.

173 in-memory tests exercise the production worker, codec and pacing, including
current/bank send/receive, request, cancellation, invalid input and disconnect.
CoreMIDI loopback is **skipped** with -10833 because its service is unavailable
from the execution environment. This is not a successful OS port-routing test.
The user has no connected physical U-110; hardware round trips remain deferred.
Upstream JUCE message assembly bounds are not certified by the bounded local FIFO.
No physical transfer or new Logic acceptance is claimed. See the processor log
and `references/panel-responsiveness-0.0.21.json` for the current preview's results.

## External factory bank software loopback

For a local regression, run:

```sh
U110ShellTest --native-ports ROM_FOLDER /absolute/path/to/U110Factory.SYX
```

This loads the supplied 64-patch bank from an external file, disables memory
protection through the firmware panel in the disposable processor instance,
and changes one stored data block through the software MIDI port. It queries
the live firmware to observe that edit before sending the 128 factory DT1
packets to the device ID discovered from the firmware. A second RQ1 reads
all 128 blocks back and checks each address and payload against the fixture,
with the same engine generation and no port overflow. No fixture or patch
capture is written to the project.

The software endpoint run passed. An independent OS availability probe
returned CoreMIDI `-10833` in this session. OS MIDI transport and physical
exchange remain separate checks.
