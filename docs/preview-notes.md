# U-110 Emulator 0.0.37

**Experimental test build** for personal exploration and demonstration. Back up important banks and test existing projects on copies.

## What changed

Since the 0.0.31 card preview, the emulator has gained shared startup defaults, better session recall and more reliable panel interaction in hosted windows. The latest 0.0.37 revision reduces work during playback, improves handover when a DAW resumes processing and provides more detail about playback and SysEx errors.

**Tools** now shows the firmware instruction address and available fault details when playback stops. **Copy diagnostics** helps capture the information before restarting.

## Platforms and testing

| Platform | Formats | Validation |
| --- | --- | --- |
| macOS 11 or later, Apple Silicon | Standalone, AU, VST3 | Universal build, local installation and same-version reinstall tested. Logic Pro recognized stereo and multi-output AU layouts. |
| macOS, Intel | Standalone, AU, VST3 | Intel code included in each universal bundle. Native Intel execution remains untested. |
| Windows x64 | Standalone, VST3 | Automated builds, tests and installer packaging passed. Installation and DAW use still need testing on Windows. |

The macOS package is unsigned and the apps use local signatures without notarization. The Windows installer has no Authenticode signature. See [test results and scope](release-readiness.md).

## Getting started or updating

1. [Download and install](../README.md#availability) your preferred format. Close your DAW and Standalone before updating. Check [installation paths and removal](installation.md) to avoid duplicate copies.
2. Supply [one supported U-110 firmware image and four wave ROMs](installation.md#rom-selection). Firmware 2.00 and 2.03 are supported. No ROMs or banks are distributed.
3. Choose the folder in **Config** and try **Audition**. Existing projects recall their own settings. Keep referenced ROM and PCM card files available.

## Known limits

- The 35 dry modes support independent outputs. The 15 effects modes use Mix only. Audible chorus and tremolo remain incomplete.
- The emulator recognizes 15 PCM card identities. Playback has been tested with SN-U110-08 and SN-U110-09.
- Physical MIDI exchange and complete hardware timing remain unverified. Check the destination patch after transferring data.

[User guide](user-guide.md) · [Known limitations](known-limitations.md) · [Troubleshooting and reports](troubleshooting.md#reporting-a-problem) · [Development history](release-history.md)
