# U-110 development plan

## Current preview

Version 0.0.37 runs the U-110 firmware in Standalone, AU and VST3. Four PCM slots, direct SysEx, project recall and shared startup defaults are available. The AU and VST3 provide a stereo Mix and six independent dry outputs in 35 modes. The 15 effects modes currently use Mix only.

Remaining work includes audible chorus and tremolo, physical MIDI exchange, and testing the installers and DAW integration on Windows and Intel Macs. See [preview notes](preview-notes.md) and [validation results](release-readiness.md).

## Historical milestones

The following notes describe what was available at each checkpoint. Earlier plans and test results reflect those versions.

Native firmware boots from external ROMs. All six panel switches and the live
LCD/LEDs are connected; all 64 internal patches produce audio and complete their
releases. Temporary and written patch edits survive project state. Factory multis
60–64 pass 30 individual-part tests and five simultaneous six-part cases, with
isolated sustain/bend/All Notes Off and volume on all six active channels. The
native-only migration removes the MVP and selector while accepting older states.

0.0.20 adds firmware-driven patch/bank `.syx` files with candidate import and
read-back verification. See [file use and limits](sysex-files.md).
0.0.21 development corrects the reproduced panel lockup and adds the live SysEx
utility. 0.0.22 adds the requested [panel and MIDI indicators](midi-indicators.md).
0.0.23 validates native part edits/splits/layers and fixes real firmware LED word
transactions plus the 64-release All Notes Off limit. See
[part editing and allocation](part-editing-and-allocation.md).

0.0.24 completes the [firmware SysEx integration](midi-and-sysex.md).
The following development step adds a repeatable [50-mode output/effects investigation](output-effects-investigation.md);
all modes and four effect parameter ranges pass, while audio routing/effects remain unfinished.

0.0.25 development implements the [dry engine routing layer](dry-output-routing.md)
for 35 non-effect modes, with 210 original-firmware assignment/isolation cases.
At that point, the host buses were still in development. The next preview added them.

0.0.26 preview connects the [35 proven dry profiles to AU/VST3 output buses](host-multi-output.md).
Full/sparse VST3 and seven-element AU routing are software-tested; Mix remains
full. The [15-mode effect control audit](effect-control-investigation.md) passes
120 endpoints, but modulation audio, effect-mode outputs and physical jack
normaling remain unfinished.

## Historical development order

| Priority | Feature | Reviewable completion criteria |
| --- | --- | --- |
| Fixed in 0.0.21 development; host confirmation pending | Intermittent panel unresponsiveness reported in 0.0.20 | Reproduced PCM table-read guard fault during patch changes with MIDI; corrected shared-latch handling with strict unsupported-context rejection; actual editor click/MIDI regression across five audio configurations passes without Panic. See [diagnosis and limits](panel-responsiveness.md); confirm the updated AU in the user's host before closing the report |
| Complete: 0.0.20 | SysEx patch/bank files | Current/64-stored-patch export; temporary/stored-subset/bank import; parser bounds, firmware DT1 application and read-back verification; project retention; setup/maps/individual parameter files remain outside this milestone |
| Native-route preview 0.0.24; OS/hardware validation pending | Live SysEx send/receive | Processor-owned ports route the live CPU's replies/dumps, with bounded host/direct input, worker TX pacing, route/boot epochs and overflow/reset handling; firmware checksum/device filtering and full bank response pass software endpoints. Original panel menus initiate transfers. CoreMIDI routing is skipped (-10833); physical testing deferred at the user's request |
| Complete: 0.0.22 preview; host confirmation pending | Panel and MIDI indicators | Wiring-confirmed red PART/EDIT LEDs use firmware latch states in D20-style caps with centred top lenses; green MIDI MESSAGE and per-channel LCD `*` hold/restore implemented, including two-digit channels and duplicate assignments. Public, processor/editor and software-transport checks pass; geometry and font retained |
| Complete: 0.0.23 representative software acceptance; host confirmation pending | Native part editing and allocation | 13 original-firmware scenarios cover custom receive channels, tone/level/pitch/envelope edits, split/layer ranges, temporary/written retention, selection/activation of part six, repeated/overlapping notes, stealing and All Notes Off isolation; actual project/editor acceptance passes. Use original fixed voice groups, not a host reserve allocator. Exhaustive 50-mode/group routing remains with the output milestone |
| In progress: 0.0.26 dry-bus preview | Original chorus/tremolo and stereo/output path | Establish board-supported effects/routing behavior from service notes and firmware; implement original chorus and tremolo plus the mix L/R path and six optional mono output buses in AU/VST3; follow firmware OUTPUT ASGN/mode routing; verify patch settings, bypass, stereo response, output isolation and host bus activation; do not add reverb as an original U-110 feature |
| 0.0.31 software acceptance | PCM expansion cards | Four slots in the front-panel and Config menus, per-instance state restore and native card tone selection. SN-U110-08 and SN-U110-09 validated in each socket. Additional library dumps and physical hardware checks remain open |
| 5 | Configuration and host integration | Uniform Config zoom preserving rack aspect ratio/LCD alignment; useful host parameters/program exposure; portable ROM-location recovery; independent instances, project save/reopen, sample-rate/device changes and offline bounce |
| 6 | Release hardening | CPU/performance profiling, overload/fault recovery and long-session stress; supported-host regression; distribution signing/notarization and reproducible release checks |

Real-host checks and performance regression run alongside every milestone; they
are not postponed until priority 5. The installed 0.0.15 AU was user-confirmed in
Logic; the user subsequently reported the 0.0.20 panel issue. Automated
processor/wrapper checks do not replace real-host acceptance of the correction.

## Panel responsiveness and MIDI feedback follow-up

The 0.0.20 report is reproduced as a PCM table-read context fault during patch
changes with concurrent MIDI. The editor disables buttons on native faults, and
Panic rebuilds the engine, explaining the apparent button lockup and recovery.
The 0.0.21 development correction tracks shared table address/bank latches across
an interrupt's voice-selector change. Public rejection tests and actual editor
stress pass; user-host confirmation remains outstanding. See
[diagnosis, regression and fidelity limits](panel-responsiveness.md). Preserve
patch RAM, bounded callback work and explicit fault reporting. Do not hide faults
or add automatic Panic to make the controls appear responsive.

The following feedback requirements are implemented in 0.0.22 and retained as
acceptance criteria. The design uses D-20-style caps with centered
top lenses. The service notes confirm red PART/EDIT and green MIDI MESSAGE LEDs.
See [wiring review and validation](midi-indicators.md).

- Draw a green **MIDI MESSAGE** LED using the existing D20-style panel artwork,
  positioned/aligned with the hardware reference near the right-hand card area.
  Flash on all external inbound MIDI messages, including channel messages,
  system/realtime and SysEx on supported inputs, even if a channel is not assigned
  to a sounding part. Audition uses the same global indicator for its notes.
  Panel actions and outgoing dumps leave it idle. Activity refreshes a 120 ms hold.
- On the normal patch LCD, temporarily replace each applicable displayed MIDI
  receive-channel number with `*` when channel data arrives: for example,
  `1 | 2 | 3 | 4` becomes `1 | * | 3 | 4` for channel 2. Follow the patch's actual
  receive-channel assignments, including duplicate assignments; do not equate
  part indexes with channel numbers. Restore the underlying number after the
  activity hold. System messages flash only the global LED. Keep firmware edit
  pages intact; apply feedback as a presentation overlay without modifying LCD
  RAM, patch data or MIDI routing.
- Verify LED idle/flash/continuous traffic, independent and simultaneous channel
  flashes, reassigned channels, duplicate assignments, number restoration and
  edit-page preservation. Include real host MIDI and the selected live SysEx input
  in coverage. Keep activity transfer bounded and allocation-free on callbacks;
  repaint from the UI timer. Check alignment at the approved rack aspect ratio
  and retain the oversized LCD and D20 font.

The next feature milestone is the original chorus/tremolo and stereo/output path,
including the firmware's group assignment matrix and optional independent buses.
Native part editing has representative software acceptance in 0.0.23; retain its
custom-edit, project, LED and allocation regressions. The 0.0.24 native-route
revision replaces the external offline-candidate transfer utility. Original
firmware owns live receive and transmit; OS MIDI routing and physical round trips
remain separate acceptance work. Virtual tests ran without a physical U-110.
The transport uses bounded complete frames and worker-side pacing.
bit-level wire timing remains unmeasured. See [current transport scope](midi-and-sysex.md).

The Mix remains dry dual mono; 0.0.26 adds independent dry taps for 35 profiles.
Physical clock-divider and analog-path fidelity
remain unmeasured. Preserve bounded callback work and worker-side file/boot/state
preparation. Never return invented hardware status values to advance firmware.
See [native-only migration](native-only.md).

The AU, VST3 and standalone use native PCM card slots. The ROM worker
validates card images and the running machine updates its socket sense and wave map. Original firmware handles Tone
Media, Tone Number, patch recall and sample playback. See the
[card inventory and probe](pcm-card-inventory.md).

The 0.0.26 preview exposes one stereo Mix bus plus six optional mono dry buses
in AU/VST3. The 35 established non-effect profiles have full/sparse software bus
acceptance. Effect-enabled profiles retain playable Mix with unavailable dry taps.
Mix is retained in full; physical jack normaling and calibrated analog summing
remain future work. Do not assume parts map permanently to output numbers.
See [host-output use and limits](host-multi-output.md).

The native effects investigation now has a repeatable service-mode diagnostic.
It verifies DAC OFFSET latches, a corrected native selector word transaction,
all 32 SOUND CHECK voice selections, and CHORUS/TREMOLO control setup. The
special completion direction/rearm protocol is traced in firmware; its clock
and audible modulation remain pending. See
[the evidence and acceptance limits](service-test-investigation.md).

Version 0.0.27 packages the service selector/table-transfer corrections and a
bounded special word-3 readback latch. It is a working native dry-audio build;
audible effects remain unfinished. Next is evidence for the physical modulation
clock and depth/stereo law, then the clocked runtime and genuine completion
cycles.
See [the exact release scope](development-0.0.27.md).

## Release-candidate sequence

1. Resolve the stereo PCM transfer. The diagnostic clock now runs the original
   firmware's completion/readback/re-arm loop and the depth sweep covers all
   480 mode/effect/depth cases. The next comparison is the MB87420 effect-RAM
   transfer, including the sample format, address mapping, wet and dry
   coefficients, and the interaction between chorus and tremolo. Use the
   [effect-RAM diagnostics](output-effects-investigation.md) to keep candidate
   models tied to observables.
2. Validate effects and routing together. Check rate and depth, depth-zero
   bypass, stereo response, bounded rendering across block sizes and sample
   rates, and isolation of the firmware's output assignments. Verify the 15
   effect profiles while retaining all 35 dry profiles. Keep six-part MIDI
   and full/sparse AU/VST3 bus layouts in regression coverage.
3. Exercise matching AU and VST3 builds in DAWs, including project save and
   reload with discrete outputs, and verify Standalone startup. Keep the
   original firmware's SysEx send/receive and factory bank round trip in the
   software baseline. CoreMIDI and any external exchange are tracked as
   environment or endpoint acceptance checks.
4. Build and sign AU, VST3 and Standalone from the same candidate source.
   Validate extracted bundles, publish their checksums and document verified
   behavior together with any deferred physical checks. Keep ROMs and private
   patch captures external.

This sequence was written for 0.0.27. A native-effects release candidate
requires a supported stereo transfer and its regression results. The current
effect hypotheses run as diagnostics.
