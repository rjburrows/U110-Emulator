# U-110 Emulator 0.0.39

**Experimental test build** for personal exploration and demonstration. Back up important banks and test existing projects on copies.

## What changed in 0.0.39

This preview follows 0.0.38. Check the Git revision in Tools when comparing builds.

Unavailable or faulted firmware no longer spends idle time trying to service queued input. When a SysEx transfer is interrupted, Standalone protects the last good resume entry. Stop the sender, reset input if needed, resend the complete transfer and verify the bank before selecting **SysEx → Resume auto-save**.

If a project cannot find its ROMs or cards, use **Config → Locate Missing Files**. Failed restores preserve saved project and standalone resume data. **Tools → Check Patch Cards** lists stored patches that depend on unavailable libraries.

All four PCM slots stay accessible when you open Config during startup. Wait for the ROMs to finish loading before inserting or removing a card. Config also includes an LCD contrast setting.

**Tools → About** shows build and licence information. Copied diagnostics omit local paths, port names and free-form status messages. See the [compatibility checks](state-compatibility.md) and [release history](release-history.md).

## Platforms and testing

The table includes historical checks. See [release readiness](release-readiness.md) for open validation work.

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
