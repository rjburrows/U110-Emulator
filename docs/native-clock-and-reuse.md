# Native playback tuning and voice reuse

The corrected firmware-controlled renderer now passes musical tuning and repeated
note-release tests with an explicit 32 kHz playback profile. This is development
after the indexed-MULUB correction. The installed 0.0.15 AU and its software-envelope
piano remain unchanged; native host playback integration is the next milestone.

## Clock profile

The historical Machine profile remains 34 kHz, preserving its prior diagnostic
traces. `ProbeOptions::playbackFrameRate=32000` selects the tested tuning candidate.
The scheduler uses exact rational CPU oscillator periods: 6000/17 per frame at
34 kHz, or 375 per frame at 32 kHz. Host resampling uses the same selected rational
position. Unsupported profiles are refused. A nondefault playback summary includes
`frame_rate_hz`; the default summary schema and historical goldens are unchanged.

Measurements come from actual audio rendered by the persistent CPU/device Machine,
with the original ROMs and firmware-issued envelopes, rather than the MVP bank/DSP.
The fundamental is measured in a window 100–600 ms after note-on. The grid resolves
0.05% of the expected frequency; acceptance is within 0.3%.

| MIDI key | Musical target | Native 32 kHz profile | Native 34 kHz control |
| --- | ---: | ---: | ---: |
| 60 | 261.626 Hz | 261.364 Hz | 277.716 Hz |
| 69 | 440.000 Hz | 440.440 Hz | 467.940 Hz |
| 72 | 523.251 Hz | 523.774 Hz | 556.478 Hz |

The 32 kHz result passes at host rates 44.1, 48 and 96 kHz. The 34 kHz control
fails the musical tolerance, approximately 6.25% sharp. Its command exits 2 as an
expected tuning failure, while its native note-release/reuse checks still pass.

This validates a practical musical clock profile. The physical frame-divider
implementation and its relation to X2/configuration remain unmeasured. Neither
silicon-exact clocking nor effects/output timing follows from these tuning tests.

## Repeated-note and overlap acceptance

One uninterrupted 48 kHz-host run performs three tuning notes, 64 isolated
staccato repeats and 64 overlapping retriggers. Notes cycle through C4/E4/G4/C5
with velocities 40 and 100. Isolated repeats hold for 100 ms and allow 1.2 seconds
for firmware release. Retriggers hold for 50 ms and wait only 50 ms after note-off,
so later notes begin while earlier releases are still active.

The run completes 131 notes, 262 partial starts and 786 UART bytes with no overrun
or disabled-receiver drop. All 31 firmware-allocated voice indices are exercised
(mask FFFFFFFE); overlap reaches nine active partials. The final enable mask is
zero and output is exactly silent. No reboot, Panic, forced voice disable, software
envelope or invented completion event is used between notes. Each new note must
allocate at least one partial; prior notes sounding cannot hide failed allocation.

Smaller 19-note runs also pass at host rates 44.1/96 kHz and under ASan/UBSan.
This does not define a hardware FIFO policy for duplicate keys, establish maximum
polyphony/voice stealing, or validate all MIDI controllers and multitimbral parts.

## Reproduce

```sh
build/u110_native_playback_probe /absolute/path/to/external/roms
build/u110_native_playback_probe /absolute/path/to/external/roms --host-rate 44100 --repeats 8
build/u110_native_playback_probe /absolute/path/to/external/roms --host-rate 96000 --repeats 8
build/u110_native_playback_probe /absolute/path/to/external/roms --frame-hz 34000 --repeats 8
```

Defaults are 32 kHz frames, 48 kHz host rate and 64 repetitions in each repeat
phase. Repetitions are bounded to 1..128. Host rates are limited to the three
tested rates. Exit 0 means musical tuning and reuse pass, 2 means musical tuning
fails, and 1 means an input/load/render/voice-release assertion failed. ROM audio
is examined in memory only, and is not written or included in the repository.
`u110_envelope_probe` also accepts `--frame-hz 32000` for selected-rate release
traces; its default remains the historical 34 kHz profile.

Public synthetic tests cover exact frame counts, sample identity and complete
CPU/device snapshot identity under irregular blocks at all three host rates.
All historical private boot/MIDI checkpoints remain unchanged. See
`references/native-clock-and-reuse.json` for captured evidence and checks.

The next step is to integrate the validated native profile into host playback
with bounded work, safe ownership, host MIDI sample timing and explicit native
controller/state acceptance. Preserve the current working piano until that
replacement passes processor, wrapper and real-host checks.
