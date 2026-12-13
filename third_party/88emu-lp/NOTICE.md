# Experimental LP reference

Unmodified files from dsp56300/gearmulator commit
be9d54a039f64fbedd4544cae0457b7bf95a715d, retrieved 2026-11-20:
source/ronaldo/custom_chips/lp/lp.cpp, lp.h and ../pcmInterpolation.h.
The Usual Suspects; LP research acknowledges ValleyBell, interpolation acknowledges
InfoSecDJ and NukeYKT. Upstream GPL version 3 is retained in LICENSE.md;
file hashes and exact source paths are recorded in references/lp-reference.json.

https://github.com/dsp56300/gearmulator/tree/be9d54a039f64fbedd4544cae0457b7bf95a715d/source/ronaldo/custom_chips/lp

Version 0.0.15 uses this unmodified LP sample kernel in the playable piano MVP.
The local wrapper supplies firmware-derived note maps, a software envelope and
32 kHz playback. It does not claim recovered native envelope or board behavior.
The separate live-machine experiment still has an unresolved native release ramp;
its FE-immediate experiment was not adopted. See docs/piano-mvp.md for limits.
The GPL reference and this AGPL project retain their respective notices/licenses.
