# Opening older U-110 projects

Each release must open valid DAW states, Standalone sessions and User Defaults written by earlier public releases. Keep a backup of the project and its original ROM and card files. The state stores references to external media. A saved project does not contain those images.

If a project cannot find its ROMs, select the folder containing the same firmware in **Config**. Reinsert a missing PCM image in its original slot. Check the patch, volume and output routing before saving a copy. Open states from newer versions in the version that saved them or a later compatible build. Downgrading may not work.

When automatic resume fails, Standalone leaves the previous settings entry intact. For a failed DAW restore within the supported size limit, the plug-in returns the original bytes on subsequent saves. Resolve the failure or use **Config → Discard Unresolved State** to abandon recovery. After confirmation, future saves use the current sounds. Keep a separate backup before discarding. A failed manual import leaves its source file on disk.

### Standalone automatic saving

Standalone checks launch preferences, active firmware, missing media, faults, transfer status and recovery state before encoding and again before replacing the resume entry. It validates the encoded state and requires a memory image. Turning off automatic resume leaves the previous entry intact. DAW project saving remains under host control.

After a failed or interrupted transfer, stop the sender, choose **SysEx → Reset input** if needed, then resend the entire bank. Verify the sounds and select **Resume auto-save** when offered. A newer interruption invalidates an earlier confirmation. The emulator cannot infer how many complete messages an external sender intended to send. Keep a backup even when no warning appears.

DAW bus connections belong to the host. Firmware, external media, host routing and improvements in synthesis can affect playback. Archive an audio render if you need the exact mix later.

## Rules for maintainers

The schema number is independent of the application version. The maximum project payload is 65,536 bytes. Existing valid payloads must remain readable. Preserve all older contracts in the schema table in `plugin/ProjectState.cpp`. Validate a candidate completely before replacing state.

| Schema | Historical behaviour |
| --- | --- |
| 1 | ROM folder with volume fixed at 0.75 on migration |
| 2 | Stored volume |
| 3 | Legacy piano or native engine selection, migrated to native |
| 4 | Optional patch RAM contents and matching SHA-256 fields |
| 5 | Explicit firmware revision |
| 6 | Timestamp and optional firmware |
| 7 | PCM slots with optional timestamp and firmware |

For new fields, define the value an older session would have used. Keep that value independent of new-instance defaults. Add a schema and a migration test before writing a new representation. Write the oldest schema that preserves the populated fields. Retain firmware support, checksum rules, slot ordering and the User Default envelope. Test both success and failed recovery, including a save before the worker finishes.

Preserve the AU type, subtype, manufacturer and bundle ID, both VST3 class IDs, parameter IDs and bus order. The initial processor exposes no custom automation parameters. When introducing parameters, record their stable IDs and ordering in the compatibility test and retain all existing assignments. The host must still be able to open Mix-only and multi-output projects.

## Release check

Build the plug-ins with testing enabled. Run the following command from the repository root using your build directory.

```sh
ctest --test-dir build/release -C Release -L compatibility --no-tests=error --output-on-failure
```

The installer workflow requires this check and the rest of the suite on macOS and Windows before packaging. A failure blocks packaging for that platform. Fix the reader or restore the published identity. Never regenerate old fixtures to make a failure pass.

Before each public release, capture synthetic snapshots using the candidate writer and compare with the [historical inputs](../tests/compatibility/README.md). Record identical versions together. Add separate inputs and expected results for changed bytes. Exercise real DAW projects and audio privately before release. Keep user sessions, ROMs and banks out of source control.
