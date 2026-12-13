# PCM reference attribution

The PCM ROM address/data line permutations and related-device transfer interpretation
were informed by Valley Bell's MAME CM-32P driver and MB87419/MB87420 sound-device
implementation, under BSD-3-Clause. Their source headers name Valley Bell.

- https://github.com/mamedev/mame/blob/master/src/mame/roland/roland_cm32p.cpp
- https://github.com/mamedev/mame/blob/master/src/devices/sound/roland_lp.cpp

Retrieved as master source through the web tool on 2026-11-20; no pinned checkout
or complete imported MAME device is claimed. The U-110 helper is an independent,
restricted implementation of a firmware-inferred idle transfer. The related driver
has documented hacks and uncertain readbacks; its playback/status assumptions
have not been adopted. See docs/stage1-wave-read.md for U-110 evidence and limits.

MAME-PCM-BSD-3-Clause.txt preserves the reference copyright and license conditions.
The original seven CPU imports are unchanged and retain their separate provenance.
