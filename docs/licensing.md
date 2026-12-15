# Copyright and licences

MIDI Vintage develops the U-110 Emulator for personal exploration and
demonstration. This describes its purpose and leaves all permissions granted by
the software licences intact. Contributors retain credit for their work.

Roland Corporation and the respective rights holders retain rights in the
original instrument, firmware, factory sounds, branding and documentation.
Roland, U-110, U-220 and SN-U110 identify the original equipment. Roland
Corporation has no affiliation with this project and has not endorsed or
sponsored it. The software licence does not cover those materials. Use only
images you are authorised to use. Do not submit ROMs, dumps or manuals.

| Component | Terms and credit |
| --- | --- |
| U-110 Emulator and adapted D-20 integration | [GNU AGPLv3](../LICENSE), MIDI Vintage and project contributors |
| JUCE 8.0.15 | Raw Material Software Limited, [AGPLv3 option and bundled dependencies](https://github.com/juce-framework/JUCE/blob/91ad83ae34a81e0833b1a2b0866f54846370ae53/LICENSE.md). See the [local integration notice](../patches/juce-8.0.15/NOTICE.md). |
| Di-111 and MAME MCS-96 | [Di-111 import](../third_party/mcs96/NOTICE.md), AGPLv3 with retained [MAME BSD-3-Clause](../third_party/mcs96/MAME-BSD-3-Clause.txt) terms |
| MAME PCM research | [Valley Bell](../third_party/pcm-reference/PCM-REFERENCE-NOTICE.md), [BSD-3-Clause](../third_party/pcm-reference/MAME-PCM-BSD-3-Clause.txt) |
| Gearmulator LP and interpolation | The Usual Suspects, [GPLv3](../third_party/88emu-lp/LICENSE.md). The [upstream notice](../third_party/88emu-lp/NOTICE.md) acknowledges ValleyBell, InfoSecDJ and NukeYKT. |
| AudioUnitSDK and VST3 SDK | Apple and Steinberg respectively. Retain the supplied SDK licences from the pinned JUCE tree. |

See [upstream sources](upstream.md) for changes and build instructions.
Mac bundles carry notices in Contents/Resources/Licenses. For a binary preview,
provide the matching source, build scripts, local patches, applicable dependency
source and notices alongside the binaries. Keep user media separate.
