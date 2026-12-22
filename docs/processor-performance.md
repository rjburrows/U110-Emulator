# Measuring processor performance

Use a Release build of `U110ShellTest` and your own ROM folder. Keep the machine on the same power profile and close other CPU-intensive programs between runs. Run from the source directory. Replace the two paths with local paths.

```sh
test_app=/path/to/U110ShellTest
rom_folder=/path/to/roms
python3 tools/benchmark.py "$test_app" "$rom_folder" --repeat 3 > performance.csv
"$test_app" --endurance "$rom_folder" 20
```

The quick benchmark starts a fresh process per case. It covers 1, 4, 8 and 16 instances and includes stereo, multi-output, silence, one part, six parts and three editor states. Use `--full` for all 1,080 combinations. A desktop session is needed for window tests. For an individual workload, use the following argument order.

```sh
# Folder, instances, Hz, frames, parts, audio channels, editor state, block count
"$test_app" --benchmark "$rom_folder" 4 48000 128 6 8 closed 1024
```

- Six parts use factory patch 60 with notes on MIDI channels 1–5 and 10. Eight audio channels means stereo Mix and six mono taps. Actual routing depends on the patch.
- CPU measures process CPU seconds per second of rendered audio, expressed as a percentage of one core. Memory is the change in process resident memory since startup, including shared caches and window resources.
- The median, 99th percentile and maximum measure microseconds for the entire batch of processors in series. A batch is late if it takes longer than the block duration. Deferred blocks count individual callbacks that could not obtain the renderer, including warm-up.
- The harness renders as fast as possible and services editor timers outside timed batches. It does not simulate the DAW scheduler, GPU composition, other plug-ins or an audio device. Compare repeated trials on the same machine before drawing conclusions about track count.
- Endurance cycles recreate the processor, change block size and sample rate, close and reopen editors, recall state, request a patch over SysEx and exercise the non-realtime processing flag. Inspect the resident memory trend after warm-up. A real DAW freeze or bounce still needs host testing.

## Comparing two builds

Save a copy of the baseline test executable before rebuilding. The following command runs the same six-part workload with 1, 4, 8 and 16 processors, reversing the order of the builds on each trial.

```sh
python3 tools/benchmark.py "$test_app" "$rom_folder" --compare /path/to/baseline-test --multi-only --repeat 4 > comparison.csv
```

Compare median CPU and 99th percentile batch times across trials. Inspect individual deadline misses as well. Avoid compiling or running bank transfers during the comparison.

The memory bus sends addresses at and above 0x2000 directly through the existing ROM and SRAM selector. On single-tick CPU requests the event check examines the active high-speed output slots, the hold register, Timer 1, ADC and serial transmitter. A due event or pending hold always invokes the original scheduler. Multi-tick requests use the original scheduler unconditionally. The test `u110_peripheral_deadlines` compares single-step and normal scheduling on the same instruction.

## Ownership and recovery

The host audio callback and idle worker share one firmware engine. The renderer lock covers firmware, audition timers, SysEx assembly and pending host replies. The idle worker yields between eight-frame slices. A returning host tries the lock once. On contention it silences that block and queues incoming MIDI without waiting.

Only the host writes deferred events. The worker publishes the firmware generation atomically. The host checks it before queuing and replaying, and discards old SysEx after an input reset. Missed time cannot be recovered. Event offsets are capped at the first new event or the final sample of the recovered block to preserve ordering.

Two preallocated JUCE buffers hold outgoing SysEx. The idle worker replenishes returned storage outside the renderer lock. A ready buffer belongs to the renderer until the host swaps it out. A paused bank is assembled incrementally. When neither slot is ready, a fixed queue holds up to 128 frames while direct MIDI and capture continue. Sustained overload can still drop host frames.

**Tools** reports lifetime counters for the instance. Stale batches indicate firmware replacement. Buffer waits indicate delayed delivery. Buffer growth indicates an unexpected change in backing storage. An input overflow discards the batch and requests Panic to release lost notes. If a SysEx transfer was interrupted, stop the sender, choose **Reset input** and resend the whole transfer.

## Private release checks

Build the candidate and the previous public tag in separate Release directories. Use the same native architecture, compiler and JUCE revision. Set `previous` to the previous tag's U110ShellTest executable. The following command alternates build order and fails if any instance count exceeds the previous median CPU by more than 10% relative. The threshold is an initial engineering choice. Check for a loaded machine or thermal changes and investigate the complete results before accepting a regression.

```sh
python3 tools/benchmark.py "$test_app" "$rom_folder" --compare "$previous" --multi-only --repeat 4 --gate > comparison.csv
python3 tools/performance_gate.py comparison.csv
"$test_app" --endurance "$rom_folder" 30
```

Two local comparisons on Apple Silicon used 48 kHz, 128 frames, six parts, eight channels, closed editors and 1,024 batches per trial. Each value is the median of four trials, in percent of one core. RSS is the median increase for the entire candidate process in the second comparison.

| Instances | 0.0.38 first | Candidate first | 0.0.38 second | Candidate second | RSS increase |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 1 | 3.25 | 3.27 | 2.72 | 2.69 | 13.5 MiB |
| 4 | 12.51 | 12.60 | 10.56 | 10.52 | 15.0 MiB |
| 8 | 23.31 | 24.71 | 20.20 | 20.58 | 17.3 MiB |
| 16 | 50.53 | 49.04 | 42.05 | 42.12 | 21.8 MiB |

Both comparisons passed. At 16 instances the first set recorded 25 late batches out of 4,096 and one deferred callback. The second recorded neither. The benchmark does not establish a safe track count in Logic. Try a 256-frame buffer for mixing, monitor the busiest audio thread, and freeze tracks if deadlines are missed. Use multiple parts in one instance when that suits the arrangement.

The extended test completed 30 cycles. The process RSS increase was 20.38 MiB after cycle 3 and 22.48 MiB after cycle 30. The test fails on growth of 32 MiB or more above the cycle 3 measurement where RSS is available. This detects large increases and cannot exclude smaller leaks.

With `U110_TEST_ROM_DIR` set to a private 2.03 ROM set, CTest runs a six-cycle check and a deterministic audio comparison. The reference is a SHA-256 digest of 900 stereo blocks, 128 frames each at 48 kHz. The test converts two overlapping notes and their release to signed 16-bit little-endian samples. The reference matched the same test linked against the tagged 0.0.38 core. No rendered audio or ROM data is stored. Investigate any mismatch before updating the digest.

For the allocation audit, run U110BundleTest with the VST3 bundle, AU bundle, ROM folder and `--native`, with `U110_TRACE_ALLOCATIONS=1`. The host callback uses a single try-lock and defers MIDI if the idle worker holds the engine. Outgoing MIDI buffers are replenished by the idle worker outside that lock. Test traces count allocations on the measured thread, including host code. A single traced event occurred in the test host's VST3 event list during 8,298 active SysEx callbacks. There were none across 3,840 active AU callbacks or three resumed callbacks per format.
