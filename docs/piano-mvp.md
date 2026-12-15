# Playable ROM piano MVP — 0.0.15

AU, VST3 and Standalone now produce ROM-based piano audio. Load the external ROM
folder, wait for **Piano ready**, and play MIDI or press **Audition**. Audition
plays middle C for half a second, then releases automatically. **Panic** stops
all voices. The output meter shows signal activity. Audition has its own controller
lane, so its release cannot stop a MIDI-channel-16 middle C. The rack volume knob controls master output. The approved 1440 x 148
faceplate, oversized LCD and D20 text metrics are retained.

This is a deliberately scoped playable piano, with simplified software envelopes.
It is not full U-110 sound-chip, six-part, patch-editor, effects or analog-output
emulation. The original 0.0.15 native FE/FC experiment failed release acceptance;
its failure record is preserved. Development after 0.0.15 corrects a CPU indexed
multiply fault and passes bounded native release checks; see
[native rate correction](native-rate-correction.md). Native host integration and
full chip fidelity remain separate work. No firmware, imported CPU or LP source was patched,
and no hardware-ready/completion signal is invented to produce MVP note-off.

## Sound and MIDI

The MVP has sixteen-note polyphony, with up to two native piano partials per note.
It reads the original internal ROM wave bytes, using the pinned LP sample decoder,
loop traversal and four-point interpolation. Each instance owns its DSP voice,
controller and resampling state. All MIDI channels play this same piano; they
have independent sustain, volume, expression and pitch bend (fixed +/-2 semitones).
Program/bank changes, SysEx, cards and panel patch editing are not implemented.
The complete 88-key range, MIDI 21..108, has firmware-derived maps. Notes outside
the firmware's piano zones are ignored rather than assigned invented mappings.

Note-on velocity uses a software squared gain curve around the native velocity-100
reference. Note-off, including velocity-zero note-on, releases the oldest held
matching note. Sustain CC64 defers release until pedal-up. CC7 and CC11 control
channel volume/expression; CC120 stops channel sound, CC123 releases channel notes,
and CC121 resets controllers. Voice stealing replaces the oldest note, with a
short output tail to reduce discontinuity. Output is bounded and dual mono.

The explicit software amplitude profile has a 2 ms attack, a 2.5-second decay
constant toward an 18% floor, and a 120 ms linear release. These are MVP choices,
not recovered Roland envelope constants. Master volume is smoothed and a tanh
output curve bounds peaks. There is no chorus/reverb, hardware pan/output routing,
DAC/sample-hold or analog reconstruction model.

The native-rate MVP sample kernel runs at 32 kHz and converts to the host rate.
The previous /1024 interpretation of X2=34.816 MHz gave 34 kHz and made the
piano approximately 6.25% sharp. A 32 kHz profile gives measured middle-C/A4/octave
peaks close to their musical targets. A possible board explanation is 34 slots
(including special selectors 32/33) x32 clocks =1088 clocks per frame, consistent
with configuration value 33; that divider interpretation is not independently
verified silicon behavior. The old experimental Machine frame profile remains
separate. Musical tuning tests protect the MVP from repeating the 34 kHz error.

## Preparation and callback ownership

The loader validates all five original ROM hashes. On its worker, it runs genuine
cold firmware boots and sends timed MIDI to record each key's two-partial start
parameters at velocity 100. Eight-key batches avoid relying on the unresolved
research envelope to free voices. A missing standard piano key is a load failure.
The resulting decoded wave map and note table live only in memory. No Roland ROM,
manual, card image or rendered waveform is packaged or saved into host state.

An immutable bank can be shared by instances in the same process, after each
instance's external ROM validation. The cache is weakly held; it does not keep ROM
wave memory alive after the last engine is destroyed. Cold preparation took about
four seconds in the local Release diagnostic; actual folder/device access varies.

A single atomic mailbox transfers prepared engines at block boundaries. The
callback retires old engines to a worker-reclaimed list, so ROM/DSP destruction
is off the audio callback. The callback does no filesystem work, CPU emulation,
worker wait or mutex acquisition. It runs only bounded LP voice DSP, resampling
and direct MIDI controls. Host MIDI sample offsets split rendering at the actual
event position; there is no asynchronous render-buffer latency or dependency on
worker scheduling during playback/offline bounce. Failed replacement retains the
previous working sound. Unload takes effect at the next block boundary.

Host state schema 2 stores external folder and master volume only. Schema 1 folder
states remain accepted. No patch RAM, ROM samples or CPU snapshot is serialized.
The LCD is a native boot snapshot; dynamic hardware editing/activity is future work.

## Using the build

The historical piano MVP required Apple Silicon and macOS 27.2 or newer.
For the current universal build see [installation](installation.md). The supplied Standalone application needs no DAW
installation: open it, choose the ROM folder, wait for Piano ready, then Audition.
Use its audio/MIDI settings if your output device or MIDI input needs selecting.
For a DAW, load the AU or VST3 on an instrument track and send MIDI to that track.
The older installed Logic bundle has not been overwritten automatically.

The bundles are locally ad-hoc signed, not notarized. Development tests exercise
the actual processor and wrappers, including ROM loading, audio and completed
note-off. A registered production DAW scan/session is a separate host check.
The local five-second audio demonstration is rendered by the real processor;
it is excluded from the distribution alongside all other rendered waveforms.

## Additional hardening

A public allocation fixture exercises 1000 note/render/controller/Audition/reset
cycles with zero C++ heap allocations in the DSP path. Public sanitizer coverage
includes the DSP and worker; JUCE/wrapper libraries are not sanitizer-instrumented.
A failed ROM replacement is tested during audible playback, and unloading is
tested to produce silence at the following callback boundary.

The direct shell-launched application once aborted inside macOS application
registration before the processor was constructed. The normal Finder launch
remained open, loaded the supplied ROM folder, and ran Audition; the user confirmed
piano audio. This is recorded separately from automated rendering checks.
