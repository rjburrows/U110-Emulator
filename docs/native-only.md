# Native-only U-110 — 0.0.19

The user requested one native engine from this release onward. The loader now
owns only NativeEngine; the PianoEngine slot, preparation cache, mode flag,
callback dispatch and checkbox are removed. Selecting a ROM folder, Reload,
project restore, Panic and Standalone startup all use the same native CPU/PCM
path. The front-panel geometry, LCD font, MIDI routing and patch bank are retained.
The plug-in reports a stable 60-second tail even before ROMs are loaded.

## Older projects

Schemas 1 and 2 (formerly implicit MVP), schema 3 engine tags, and schema 4 native
or piano tags remain valid inputs. All restore into native playback. The existing
folder and master trim are preserved; schema 1 retains its 0.75 default trim.
Schema-4 patch RAM keeps its size and SHA-256 validation and is restored before
firmware startup. New state remains schema 4 and always saves engine=native.
Invalid state or failed ROM replacement still preserves a valid running session.

An old MVP project may sound different: native firmware determines patch receive
channels, velocity, envelopes, note release and part controllers. The old MVP
played a simplified piano on every MIDI channel. It had no native patch RAM to
migrate. Its former selection is not a request to recreate that behavior.

## Validation

Acceptance covers default native loading, old schemas with actual ROMs, legacy
piano-tagged patch-bank restoration, editor absence of the selector, native
callbacks at 44.1/48/96 kHz, GUI panel/patch state, Audition/Panic, failed loads,
concurrent reload/unload, and actual AU/VST3 discovery/render/multi-part checks.
Public tests remain ROM-free; original firmware/wave files stay external.
Historical MVP diagnostic source/tests and immutable releases remain as provenance;
they do not provide a selectable product engine.

SysEx patch files are added in 0.0.20; see [file scope](sysex-files.md). Live
SysEx, chorus/tremolo, physical output routing, PCM cards and Config zoom remain
pending. The audio mix remains dry dual mono. This release is ad-hoc signed and
not installed automatically. New Logic project save/reopen, independent instances
and offline bounce still require real-host acceptance.
