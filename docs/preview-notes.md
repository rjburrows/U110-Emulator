# U-110 Emulator 0.0.38

**Experimental test build** for personal exploration and demonstration. Back up important banks and test existing projects on copies.

## In development

The [unreleased changes](release-history.md#unreleased) include recovery of missing media, LCD contrast and more private diagnostics. The published downloads below remain at 0.0.38.

## What changed in 0.0.38

This preview reduces CPU work during firmware playback. Ordinary memory reads bypass unrelated device checks. The processor checks active timer deadlines before rescheduling peripherals. The firmware clock and audio rate are unchanged.

When a DAW resumes processing, the emulator preserves the timing of queued MIDI events where possible and discards events from a previous firmware session. A paused SysEx bank can be handed back to the host in one buffer. If a transfer overflows, stop the sender, choose **Reset input** and resend the complete transfer. **Tools** shows the new counters.

The macOS standalone app has a native title bar, updated Dock icon and an **Options** menu in the menu bar.

## Platforms and testing

| Platform | Formats | Validation |
| --- | --- | --- |
| macOS 11 or later, Apple Silicon | Standalone, AU, VST3 | Universal bundles and direct plug-in loading tested. Logic Pro stereo and multi-output discovery was checked on 0.0.37. |
| macOS, Intel | Standalone, AU, VST3 | Intel code included in each universal bundle. Native Intel execution remains untested. |
| Windows x64 | Standalone, VST3 | Automated builds, tests and installer packaging passed. Installation and DAW use still need testing on Windows. |

The macOS package is unsigned and the apps use local signatures without notarization. The Windows installer has no Authenticode signature. See [previous host checks](release-readiness.md) and [processor benchmarks](processor-performance.md).

## Getting started or updating

1. [Download and install](../README.md#availability) your preferred format. Close your DAW and Standalone before updating. Check [installation paths and removal](installation.md) to avoid duplicate copies.
2. Supply [one supported U-110 firmware image and four wave ROMs](installation.md#rom-selection). Firmware 2.00 and 2.03 are supported. No ROMs or banks are distributed.
3. Choose the folder in **Config** and try **Audition**. Existing projects recall their own settings. Keep referenced ROM and PCM card files available.

## Known limits

- The 35 dry modes support independent outputs. The 15 effects modes use Mix only. Audible chorus and tremolo remain incomplete.
- A sample from each of the [19 recognised card libraries](pcm-card-inventory.md) has played in software. Individual tones may vary.
- Physical MIDI exchange and complete hardware timing remain unverified. Check the destination patch after transferring data.

[User guide](user-guide.md) · [Known limitations](known-limitations.md) · [Troubleshooting and reports](troubleshooting.md#reporting-a-problem) · [Development history](release-history.md)
