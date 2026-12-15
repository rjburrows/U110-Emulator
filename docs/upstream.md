# Upstream sources and modifications

[Third-party provenance](../THIRD_PARTY.md) records the source revisions,
hashes and generated CPU changes. [Copyright and licences](licensing.md)
links the original notices. The inherited CPU notice uses historical D-20 paths.

- The CPU is derived from Di-111 through D-20. The build generates corrections
  for ADC timing, indexed multiply, stalled dispatch, MIDI timing and external
  word writes. See [engineering history](engineering-history.md).
- The LP reference comes from [Gearmulator](../third_party/88emu-lp/NOTICE.md).
  The local [card wave mapping recipe](../cmake/LpCardWaveMap.cmake) applies
  to the build copy. The imported files remain pinned.
- [JUCE preparation](../cmake/PrepareJuce.cmake) applies the standalone state and
  VST3 SysEx changes. The [MIDI preparation script](../tools/prepare_midi.py)
  checks five upstream files before adapting the D-20 bounded MIDI input code.
  See the [MIDI notice](../patches/juce-8.0.15/NOTICE.md) and
  [macOS hosted mouse changes](hosted-mouse.md).
- [Build instructions](../README.md#build-and-test) pin the JUCE commit.
  Keep the JUCE checkout separate from the build and source distribution.
  Preserve JUCE's module headers, dependency terms and SDK notices.
