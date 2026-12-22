# U-110 documentation

New to the emulator? Start with [installation and ROM requirements](installation.md), then [play your first sound](user-guide.md#first-sound).

## Getting started

- [Preview notes and platform support](preview-notes.md)
- [User guide](user-guide.md)
- [Standalone audio, MIDI and session files](standalone.md)
- [Saving sounds and banks](standalone.md#save-a-session-or-bank)
- [Opening older projects and recovering saved states](state-compatibility.md)
- [Updates and uninstallation](installation.md#updates-and-uninstallation)

## Using the instrument

- [Front-panel controls and Page Jump](user-guide.md#using-the-front-panel)
- [Editing and writing patches](user-guide.md#editing-and-writing-a-patch)
- [Playing six parts](user-guide.md#six-parts-in-one-daw-instance)
- [Recording separate outputs](host-multi-output.md)
- [MIDI, SysEx, Logic Pro and Edisyn](midi-and-sysex.md)
- [PCM cards and supported libraries](pcm-cards.md#insert-or-remove-a-card)
- [Startup defaults and session recall](startup-defaults.md)

## Support

- [Troubleshooting](troubleshooting.md)
- [Known limitations](known-limitations.md)
- [Reporting a bug](../CONTRIBUTING.md) · [Sensitive reports](../SECURITY.md)
- [Copyright and licenses](licensing.md)

## Development

- [Building and testing](../README.md#build-and-test) · [Installer packaging](packaging.md)
- [Processor benchmarks, thread ownership and recovery](processor-performance.md)
- [Validation results](release-readiness.md) · [Development plan](development-plan.md)
- [Processor and sound engine sources](upstream.md) · [Firmware boot probe](boot-probe.md)
- [macOS hosted mouse input](hosted-mouse.md) · [Service tests](service-test-investigation.md)
- [Routing architecture](dry-output-routing.md) · [Host output validation](host-multi-output.md)

## Historical engineering notes

These records describe earlier versions. Some tests used private ROMs, traces and logs that are excluded from the release. Use the [user guide](user-guide.md) for current controls.

- [Release history](release-history.md) · [Engineering history](engineering-history.md) · [0.0.27 checkpoint](development-0.0.27.md)
- [Hardware evidence](hardware-evidence.md) · [Initial boot](stage0.md) · [Boot bus](stage1-boot-bus.md) · [Banked memory](stage1-banked-memory.md)
- [PCM initialization](stage1-pcm-initialization.md) · [LCD](stage1-lcd.md) · [Analog inputs](stage1-analog.md) · [Panel inputs](stage1-panel.md)
- [Wave reads](stage1-wave-read.md) · [Port 1](stage1-port1.md) · [Output controller](stage1-output-control.md) · [Mute input](stage1-mute-input.md) · [Card detection and MIDI](stage1-card-sense-midi.md)
- [Initial loader](initial-loader.md) · [Piano prototype](piano-mvp.md) · [Native pilot](native-host-pilot.md) · [Project migration](native-only.md)
- [Front panel](front-panel.md) · [Patch handling](panel-patches.md) · [Indicators](midi-indicators.md) · [Panel responsiveness](panel-responsiveness.md)
- [Six-part playback](six-part-playback.md) · [Part editing](part-editing-and-allocation.md) · [Tuning and voice reuse](native-clock-and-reuse.md)
- [Envelope diagnostics](native-envelope-diagnostics.md) · [Release-rate correction](native-rate-correction.md) · [Output research](output-effects-investigation.md) · [Effects controls](effect-control-investigation.md)
- [Early file imports](sysex-files.md) · [Earlier offline SysEx utility](live-sysex.md)
