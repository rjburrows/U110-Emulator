# U-110 development history

These notes describe the scope at each checkpoint. For current behavior, see the [project README](../README.md).

### 0.0.39

- Idle workers stop servicing unusable firmware while replacement engines can still take over.
- Standalone checks the session before and after encoding. Interrupted input pauses automatic saving until reviewed.
- Tools reports callback timing, format, host, direct MIDI routing and recovery status. Use Copy diagnostics for the full report.
- Installer checks cover version tags, package receipts and upgrade destinations. See [release policy](packaging.md#version-policy).

- Protected saved projects and Standalone resume after failed restores. [Compatibility checks](state-compatibility.md) cover schemas 1–7 and both previous public writers.
- Added **Locate Missing Files**, a report of [stored patches that need PCM cards](pcm-cards.md#checking-a-bank), and a shared LCD contrast preference.
- Config keeps all four PCM slots accessible while the ROMs load. Insert and Remove become available when loading finishes.
- **Tools** now includes build and licence information. The clipboard report omits local paths and free-form error text.
- Added CPU and audio comparisons, memory and multi-instance tests, malformed input cases and installer checks. See [local results and outstanding checks](release-readiness.md).

### 0.0.38

- Reduced firmware memory and timer processing costs and shortened idle rendering slices.
- Preserved deferred MIDI ordering across DAW pauses, isolated firmware reloads and added preallocated SysEx output buffers.
- Added transport diagnostics, hidden editor optimizations, [repeatable performance comparisons](processor-performance.md) and session endurance tests.
- Updated standalone artwork and macOS Dock handling. The macOS standalone app now uses a native title bar and menu bar.

### 0.0.37

- A returning host uses a nonblocking handover. If the idle worker still owns
  a firmware slice, the host clears that block and defers MIDI in order to the
  start of its next available block. Tools counts deferred blocks. The 8 KiB
  queue discards incomplete transfers and requests a restart on overflow.
  Repeat the transfer if the overflow counter advances.
- Quiet instances can park earlier. Active voices, incoming SysEx, pending
  panel operations and audition notes extend background service. The MIDI
  worker remains available for firmware replies even without a selected port.
- Mix-only rendering skips optional routing work. Tools shows enabled mono
  buses and dual-mono stereo pairs. CC121 resets the audition sustain guard
  on the addressed channel. MIDI still reaches the native firmware.
- Playback faults identify the failed operation. A repeat fault during warm
  recovery prompts the user to save sounds before considering a cold boot.
  Cold boot remains manual and initializes factory sound RAM.
- Added synthetic checks for host contention, exception recovery, configuration
  commit failures, repeated captures and boot recovery. Run the JUCE shell
  test with `--synthetic-worker` without a ROM folder.

### 0.0.31

PCM cards can be inserted or removed while the original firmware stays on its
current screen. The card check rejects duplicate image contents and reports
which slot already holds the image.

### 0.0.30

Adds PCM card menus for all four slots, with inserted cards shown on the front
panel and remembered in DAW projects and the standalone session. Original
firmware handles card tone selection and patch playback. See
[PCM card setup and verified images](pcm-card-inventory.md).

### 0.0.27

0.0.27 adds native selector-word/table-transfer corrections and the special
word-3 readback latch used by the firmware's chorus/tremolo completion handlers.
The service diagnostic reaches all 32 voice selections and both effect-control
tests. **Audible chorus/tremolo remains unfinished**; this is a working native
dry-audio build, not a completed effects implementation. PCM cards remain
deferred until suitable U-110 images are available. See
[the 0.0.27 scope](development-0.0.27.md).

### 0.0.26

0.0.26 preview adds [six optional mono output buses in AU/VST3](host-multi-output.md)
alongside the full stereo Mix. They support 35 non-effect output modes. The 15
effect-enabled modes retain Mix playback with silent independent buses; original
chorus/tremolo audio and physical jack normaling remain unfinished.

### 0.0.25

0.0.25 development adds [six dry engine streams](dry-output-routing.md),
validated across non-effect output modes. That engine-only checkpoint retained
the host mix pair; 0.0.26 adds the limited host bus bridge described above.

### 0.0.24

Development preview 0.0.24 adopts D20-style Config, SysEx, Audition and Tools,
native Cold/Warm boot, and live firmware SysEx routes. External file helpers,
Panic and Reload are removed from the editor. The LCD loses blank margin while
retaining all 16 characters. See [menus, boots, transport and limits](midi-and-sysex.md).
The subsequent [output/effects audit](output-effects-investigation.md) visits
all 50 native output modes and all four effect parameter ranges; routed/effected
audio is still the next implementation checkpoint.

### 0.0.23

Development preview 0.0.23 validates custom native part editing, splits/layers and
saved edits, corrects real firmware PART/EDIT LED word writes, and extends bounded
All Notes Off isolation to a full MIDI keyboard. See
[part editing, allocation and limits](part-editing-and-allocation.md).

### 0.0.22

Development preview 0.0.22 adds D20-style caps with centred red PART/EDIT LEDs,
green inbound MIDI MESSAGE activity and per-channel LCD `*` feedback.
See [wiring, behavior and tests](midi-indicators.md).
It retains the 0.0.21 correction for a reproduced panel lockup during MIDI playback;
see [diagnosis and tests](panel-responsiveness.md). It also includes the new
[live MIDI/SysEx utility](live-sysex.md), software-tested with OS MIDI routing
and physical hardware validation still outstanding. The preview does not install
plug-ins automatically.

### 0.0.20

Version 0.0.20 runs **native U-110 only** in AU, VST3 and Standalone. Choose the
external ROM folder and wait for U-110 ready. The piano MVP and engine selector
have been removed from the product. The approved rack proportions and D20 LCD
font metrics are unchanged.
