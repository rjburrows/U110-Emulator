# U-110 documentation

The three emulators run original Roland firmware using ROMs supplied by the user. The firmware handles instrument operations such as panel edits and MIDI messages. Each project's host adapter connects its emulated instrument to the editor, audio outputs and host session. The sound hardware differs by model.

The U-110 combines six firmware-controlled parts with native PCM playback. The host exposes independent dry outputs. Service-program completion for the effect controls and audible chorus/tremolo are separate milestones.

Start with [installation](installation.md), [known limitations](known-limitations.md) and [copyright and licences](licensing.md).

## Using the instrument

- [Startup default and session priority](startup-defaults.md)

- [U-110 drawn front panel (0.0.8)](front-panel.md)
- [Native panel and internal patches — 0.0.17](panel-patches.md)
- [Panel and MIDI indicators — 0.0.22 preview](midi-indicators.md)
- [Six-part playback and independent controllers — 0.0.18](six-part-playback.md)
- [Part editing and allocation — 0.0.23 preview](part-editing-and-allocation.md)
- [Optional dry host outputs — 0.0.26 preview](host-multi-output.md)
- [D20 menus, power and native SysEx — 0.0.24](d20-menus-native-sysex.md)
- [Native-only U-110 — 0.0.19](native-only.md)

## How the emulator works

- [Native playback tuning and voice reuse](native-clock-and-reuse.md)
- [Dry output routing checkpoint — 0.0.25 development](dry-output-routing.md)
- [Native envelope diagnostic checkpoint (historical, before CPU correction)](native-envelope-diagnostics.md)
- [Native release-rate CPU correction](native-rate-correction.md)
- [Panel responsiveness correction — 0.0.21 development](panel-responsiveness.md)
- [Hardware evidence (Stage 0 baseline)](hardware-evidence.md)
- [PCM card inventory](pcm-card-inventory.md)

## Validation and development

Public tests use synthetic inputs. ROM-backed checks exercise the firmware. Host and physical-hardware observations apply to the versions and setups recorded in each report.

- [U-110 feature development plan](development-plan.md)
- [Native service-test investigation](service-test-investigation.md)
- [Effect control investigation — 0.0.26](effect-control-investigation.md)
- [Output/effects investigation — first checkpoint, 0.0.24](output-effects-investigation.md)
- [Firmware boot probe](boot-probe.md)

## Historical checkpoints and investigations

- [U-110 development history](release-history.md)
- [Version 0.0.27 development build](development-0.0.27.md)
- [Initial AU / VST3 / Standalone loader (0.0.7)](initial-loader.md)
- [Playable ROM piano MVP — 0.0.15](piano-mvp.md)
- [Native piano host pilot — historical 0.0.16](native-host-pilot.md)
- [U-110 SysEx patch files — 0.0.20](sysex-files.md)
- [> Historical offline-candidate utility (0.0.21–23). The 0.0.24 product now uses](live-sysex.md)
- [Stage 0 checkpoint](stage0.md)
- [Stage 1 analog-input checkpoint (0.0.6)](stage1-analog.md)
- [Stage 1 banked-memory checkpoint (0.0.3)](stage1-banked-memory.md)
- [Stage 1 boot bus: first device checkpoint (0.0.2)](stage1-boot-bus.md)
- [Empty-card idle, persistent machine and UART MIDI (0.0.14)](stage1-card-sense-midi.md)
- [Stage 1 LCD checkpoint (0.0.5)](stage1-lcd.md)
- [D20 LCD rendering and wired ALL MUTE bit tests (0.0.13)](stage1-mute-input.md)
- [Output-controller writes and first native patch display (0.0.12)](stage1-output-control.md)
- [Stage 1 panel-input checkpoint (0.0.9)](stage1-panel.md)
- [Stage 1 PCM initialization checkpoint (0.0.4)](stage1-pcm-initialization.md)
- [Stage 1 Port 1 RMW checkpoint (0.0.11)](stage1-port1.md)
- [Stage 1 wave-ROM transfer profile (0.0.10)](stage1-wave-read.md)
