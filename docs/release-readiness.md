# U-110 Emulator validation

## Local 0.0.39 development checks

The comparison baseline for 0.0.39 is **0.0.38**.

Local build `3dbf52d1fbf3` passed all 43 configured tests, including the historical state fixtures, deterministic audio, private ROM checks, packaging policy and source screening. Ten additional Config stress runs covered first load, firmware change, failed restore and recovery. Separate runs passed 141 PCM checks, 62,458 software MIDI and firmware checks, 20,748 panel/MIDI checks and 22,047 private-ROM processor checks. CoreMIDI was unavailable.

The local app, AU and VST3 have both architectures and passed ad hoc signature verification. The native test host exercised AU ClassInfo and VST3 state, playback, six-part routing and note release. Across four instrumented runs the AU had no traced allocations, the VST3 host event list had one per run, and first resumed blocks had none. Active SysEx timing had outliers up to 94 ms on AU and 30 ms on VST3. Repeat under controlled host load and investigate [timing variability](processor-performance.md#local-stability-measurements) before making real-time claims.

The public 0.0.38 checksums matched all four downloads. Both ZIPs passed archive checks and the expanded Mac package matched its ZIP, receipt IDs, upgrade settings, versions and destinations. These checks did not install or upgrade software.

### Release checks and outstanding host testing

- The earlier 0.0.39 build passed on Windows. The hosted Apple Silicon job [ran out of capacity](https://github.com/rjburrows/U110-Emulator/actions/runs/51202814888). The [Intel retry](https://github.com/rjburrows/U110-Emulator/actions/runs/51209862462) could not discover the AU after refreshing the registry. The release workflow requires auval on the final binaries. Direct AU hosting does not establish system registration.
- Run fresh Windows and macOS jobs for each release revision. Confirm the version across guides, bundles, installer metadata, release and tag, then update the public download link. Do not reuse artifacts from the earlier build.
- Upgrade from 0.0.38 on test systems. Verify the previous ROM folder, Standalone state, default, card assignments, plug-in paths and uninstall entry. Open copies of real stereo and multi-output Logic projects and VST3 sessions. Check first-click response, paused playback, IAC transfers and export. Test on native Intel and Windows hosts. Physical hardware exchange remains unverified.

### Historical candidate results

The [earlier candidate workflow](https://github.com/rjburrows/U110-Emulator/actions/runs/51198766904) tested an earlier revision before the version update and local stability work.

- All 43 configured macOS tests passed on Apple Silicon, including private ROM tests. The universal builds contain arm64 and x86_64 code. Native Intel playback remains untested.
- The two historical writers produced identical synthetic fixtures. Migration, malformed state, missing ROMs, invalid card images and truncated SysEx tests passed. Sixteen overlapping project restores included four unavailable ROM folders and four missing card references. Each track recovered its own volume after relinking.
- Each of 19 libraries passed a firmware write, playback and recall check. The patch report detected the missing library after removing its assignment from the test snapshot. A separate 141-check run included a wrong replacement image and recovery with the correct image. Config layout checks covered all eight zoom levels.
- Direct loading of both macOS plug-in formats passed, including multi-output routing and first callbacks after idle. A trace recorded one allocation in the JUCE VST3 test host's event list during active SysEx and none in the AU test or the first resumed blocks. The [CPU and endurance results](processor-performance.md#private-release-checks) describe the workload and timing variability.
- Both previous 0.0.38 ZIPs passed the new archive audit. The previous macOS installer matched the ZIP component files. The candidate workflow passed both platform installer audits, pluginval and auval. The local pluginval binary terminated while registering its macOS application, including when invoked with only its help option. It never loaded the candidate. The local auval listing did not expose the candidate. CoreMIDI was unavailable.
- Repeat Logic stereo and multi-output recall, first-click, IAC and third-party DAW tests on a copy of a project. Hardware exchange is still outstanding.

## Historical 0.0.37 preview review

Local review, 15 December 2026. Installer checks updated 18 December 2026. The public description is **experimental test build**.
The macOS target is universal (arm64 and x86_64). See [limitations](known-limitations.md).

## Evidence

- All 33 configured release tests passed with private firmware tests enabled.
  All 140 PCM card checks passed, including unknown and oversized replacements.
  All three local products passed strict ad hoc signature verification.

- All 25 core tests passed in Debug with AddressSanitizer and UndefinedBehaviorSanitizer.
  The private JUCE MIDI parser target also passed under both sanitizers.
  This coverage excludes a full instrument running in a DAW under sanitizers.
- The parser exercises 265, 266 and 267 bytes, fragmented messages, interleaved
  clock and reset, a 256 KiB input, missing terminators, malformed UMP packets
  and successful input after reset. Direct input tests check the five-second
  timeout with no further SysEx callbacks. The port now reports closed as soon
  as reset starts, preventing premature reuse of the old connection.
- Native firmware tests passed 22,044 checks, including 176 virtual MIDI checks.
  A separate editor/MIDI stress run passed 20,748 checks. Tests used private
  ROMs and software MIDI endpoints. CoreMIDI was unavailable.
- Ten cycles alternated Audition and host note-on after Panic and an idle
  interval. Two callbacks were deferred during one successful run. The test
  bounds retries, sends each event once and checks rendered sound. This
  demonstrates a plausible timing cause for earlier intermittent failures.
  Recheck on real hosts under load before claiming a definitive fix.

## Repeat locally

Follow [build and test](../README.md#build-and-test). Use separate build
directories for release and sanitizer configurations. For the private tests,
configure the plug-in build with `-DU110_TEST_ROM_DIR=/absolute/path/to/roms`.
This adds user default and suspended Panic stress tests. From the build directory
with local variables pointing to authorised inputs, run each test independently.

```sh
ctest --output-on-failure
ctest -L compatibility --no-tests=error --output-on-failure
plugin/U110ShellTest --first-config
plugin/U110ShellTest --paused-panel "$rom_dir"
plugin/U110ShellTest --native-ports "$rom_dir"
plugin/U110ShellTest --pcm-cards "$rom_dir" "$card08" "$card09"
plugin/U110ShellTest --panel-midi-stress "$rom_dir"
plugin/U110ShellTest "$rom_dir"
```

After header or wrapper changes, refresh build dependencies and relink the test host as well as the bundles. Run the source snapshot audit from a Git checkout. For direct native AU and VST3 state and allocation tests follow [the private checks](processor-performance.md#private-release-checks). Exercise the previous public installer separately from the new build.

## Historical publication checks

The local Git history, index, object store, existing maintenance ZIP and
current product directories were screened for private media, local paths and
common credential patterns. A Windows developer path is part of the pinned
upstream mcs96_cpu.h provenance comment. It was retained unchanged.
Do not publish the maintenance ZIP as the preview. It predates the MIDI changes.
Repeat the audit on the exact tagged source and final distribution.

Before distributing binaries, verify matching source, dependency notices,
package contents and signatures. Test a clean account, Logic stereo and
multi-output, first-click handling, project recall, IAC transfers and physical
MIDI. The [installer workflow](packaging.md) passed for macOS universal and
Windows x64 on commit `a8a1a5e`, including combined checksum verification.
Windows installation and DAW testing, Intel Mac testing and Apple notarisation
remain outstanding.

## Local packaging preparation

The AU, VST3 and standalone compiled with both arm64 and x86_64 slices.
Architecture, minimum deployment target (11.0), version, system dependencies
and ad hoc signatures were checked on Apple Silicon. Intel execution is
untested. All 32 tests in the universal configuration passed on Apple Silicon,
including ten packaging checks grouped into one CTest entry. The staging audit included matching project files, third-party
notices and all three products. This initial check covered ZIP staging only. The Windows
layout and version checks used synthetic files and simulated version queries.

## Phase 7 local validation, 15 December 2026

On Apple Silicon, the universal manual ZIP passed signature and architecture
checks. A temporary home with separate preferences exercised clean copies,
upgrade from arm64-only AU and VST3 copies, backup verification and a second
unchanged installation. The installed standalone matched the ZIP. This exercise
did not use a new macOS account or run an installer.

- The bundle host loaded the AU and VST3 before and after upgrade, rendered
  native audio, checked note release and verified independent output routing.
  VST3 discovery, editor and state checks passed. During active SysEx one
  allocation was traced to the test host's JUCE MidiEventList::addEvent.
  No allocation was observed on either first-resumed-block test.
- Tests passed for 1,949 multi-output checks, 31 ROM and standalone persistence
  checks, 16 overlapping launches, user defaults, host state priority and
  hide/reopen with suspended processing.
- Software endpoints returned both synthetic DT1 packets byte for byte on AU
  with safe pacing off and on, and on standalone with pacing off. To repeat
  from the source root with private ROMs, run
  `python3 tests/direct_sysex_roundtrip.py "$build/plugin/U110ShellTest" "$rom_dir"`.

Apple's validator could not enumerate even the system instruments in this test
environment. CoreMIDI was unavailable. Direct AU loading does not establish
system registration. Verify registered AU operation, Logic stereo and seven
stereo outputs, first-click response, saved project recall and real IAC traffic
with the universal plug-ins installed before marking host validation complete.

After the local upgrade, the installed standalone, AU and VST3 matched the
tested ZIP and passed strict signature checks. Each included arm64 and x86_64.
Direct tests of the installed plug-ins passed native playback, note release,
six-part isolation and output routing. The validator still listed no Audio
Units. The separate Logic check below supersedes this registration result.


## Logic Pro 13.0.1 on Apple Silicon

Logic listed MIDI Vintage → U-110 Emulator in Stereo and Multi-Output
(7xStereo). Both formats opened in a fresh two-track project and reported
firmware 2.03 ready. Config responded on first interaction in each editor.
The stereo instance reported its direct IAC input ready with output disabled.
No external hardware was connected for this test.

The project closed successfully. Logic stayed open without a project, and
accessibility calls timed out until the project was reopened from Finder.
After reopening, both editors reported Loaded Previous state. Stereo volume
returned to 0.42 and multi-output to 0.56. The earlier timeout does not
establish a plug-in hang. Ten direct AU/VST3 host load and exit cycles also passed.

Direct ports are excluded from project state. After reselecting the stereo
instance's IAC input and leaving direct output disabled, a Logic External MIDI
track sent one temporary-patch RQ1 via IAC. The stereo AU reported Received 1,
Sent 0 and Captured 276 bytes, matching the expected length of two 138-byte
DT1 frames. This verifies live input and firmware response capture. It does
not verify the response contents, an external return path or a full bank write.

## macOS package validation, 15 December 2026

The local 0.0.37 universal package installed the standalone, AU, VST3 and
documentation system-wide. All four receipts were present. The three installed
bundles passed signature and architecture checks, with no user copies remaining.
Direct AU and VST3 loading passed. Command-line AU discovery failed in the test
environment. The tester confirmed both stereo and multi-output discovery in Logic.

The tester repeated the same-version installation and confirmed standalone
ROM location and state retention and Logic project recall. Upgrading from
an older system-wide package and a fresh account remain untested. The local
package is unsigned and unnotarised.
