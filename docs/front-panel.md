# Front-panel design history

For current controls see the [user guide](user-guide.md#using-the-front-panel). The original design notes below describe earlier builds.

The 0.0.28 faceplate uses the supplied U-110 hardware photo for the left-hand
branding and controls. The blue PCM SOUND MODULE legend extends above the
left edge of the LCD bezel. The panel includes six buttons, four card slots,
a 16-column LCD, red PART and EDIT lamps, and a flat green MIDI MESSAGE bar.

Version 0.0.24 introduced Config, SysEx, Audition and Tools and retained 16 LCD characters.

0.0.22: firmware-connected controls/LCD, D20-style caps with centred red
PART/EDIT lenses, green MIDI MESSAGE and per-channel LCD feedback are implemented.
See [current indicator behavior](midi-indicators.md). The text below preserves
the historical 0.0.8 geometry checkpoint.

Version 0.0.13 retains this approved geometry unchanged and implements the
approved D20 LCD text-rendering match. The native P-01:Ac.Piano data is
unchanged. See [the current checkpoint](stage1-mute-input.md). The historical verification and
host observations below apply to 0.0.8 and 0.0.7 respectively.

The accepted base faceplate is **1440 x 148**, approximately **9.73:1**. The user
approved this wider, slimmer proportion on 20 November 2026. Preserve this ratio
when adding uniform zoom to the future Config page; zoom is not implemented here.
The editor adds a separate ROM/status strip below the hardware faceplate.

The layout follows the supplied U-110 photo and the user's edited slim-panel
reference, using the D20 project's drawn-panel aesthetic: charcoal faceplate,
restrained bevels, muted cyan/gray lettering, drawn caps/recesses and a green LCD.
No photo texture, wear or reference-image bitmap is embedded in the product.

Left-to-right order is Roland/U-110/PCM Sound Module branding above phones and
volume, the oversized LCD, six buttons, and four PCM card slots in two rows.
The LCD bezel remains 340 x 98 at base scale. The actual main label and bezel top
were visually aligned in a two-times-scale render. Button legends share their
cap column centers; both card rows share the corresponding button row centers.
Phones and volume labels share their control centers. The two LCD character rows
and their occupied dot field are centered in the glass. No component is clipped.
This is an illustrative layout from angled/cropped references, not a dimensional
replica or an identified hardware CGROM/font reproduction.

## Display and control behavior

For Page Jump, Command-click PART/JUMP on macOS or Ctrl-click it on Windows to hold it, then click Left, Right, DEC
or INC/ENTER to recall the assigned Page Mark. The held cap has a blue outline.
The regular click releases the combination. Command-click PART/JUMP again to
release it without pressing a second button. See the owner's manual, page 45.

The LCD reads the immutable firmware snapshot, including the known CGRAM bits
for uploaded custom glyphs. Ordinary characters use an approximate monospaced
font, as in the D20 visual approach. Part/Edit indicators read the existing native
flip-flop latch; there is no fabricated activity animation or patch display.

The current native startup check clears its banner before stopping at the first
switch-scan read, so the loaded LCD is correctly blank. Before ROMs are loaded,
the LCD is unlit. The six buttons, volume knob and four card slots remain disabled
and do not imply functioning panel input, gain, card presence or card loading.
Those engine paths remain unfinished. The phones socket is drawn only.

ROM selection, validation, reload and folder-reference persistence retain their
0.0.7 behavior. The editor is 1440 x 284 including the separate setup/status area;
this extra utility area is not part of the 9.73:1 hardware ratio.

## Verification

Nine Release CTest suites pass. The shell fixture checks six disabled hardware
buttons, four inert card slots, a disabled volume control, unclipped component
bounds and separation from ROM utilities. Synthetic render checks exercise native
CGRAM data and Part LED changes without mutating snapshots. Private-ROM tests
render the actual complete editor and rack component at two-times scale and check
processor isolation, folder persistence and editor reopening. Visual inspection
confirmed the final approved proportions, alignment, spacing and unclipped legends.

Seven core/worker suites also pass ASan/UBSan; the JUCE editor/wrappers are not
sanitized. The unchanged private-ROM engine regression still stops at PC 0x4118
reading 0x1300, with 42,856,833 oscillator periods completed. Full boot, panel
input, MIDI and PCM audio remain ahead.

## Host acceptance recorded during this step

With an explicit filesystem permission grant, 0.0.7 was installed into the user's
AU and VST3 folders without changing the installed D20/Di-111 bundles. Logic's
Plug-in Manager displayed U-110 Emulator 0.0.7 as compatible; its real AU editor
opened and showed the selected external ROM folder as ready after validation.
A native folder chooser appeared after a delay; no chooser code change was made
on the basis of that observation. Command-line auval could not discover the
component in this runtime, so no auval pass is claimed.

The separate Logic test project was saved/reopened, but restored ROM state was
not verified. Bitwig discovery/project restoration remain unverified. These
observations apply to 0.0.7; the new 0.0.8 bundles pass the automated real VST3 and
direct AU-factory checks, not an additional Logic/Bitwig session test.
The installed/open Logic version has not been replaced while the host is running.

See the [current panel image](images/u110-panel.png). The original reference photos remain external.

## D20 LCD consistency implemented in 0.0.13

LCD character spacing, cell alignment and dot/custom-glyph rendering now match
the D20 for consistency. Both request the same default monospaced font at size 21;
U-110 now also uses D20's 14.9 pitch, 15 x 31 left-aligned cells, 35-unit row
spacing and custom-glyph/dot dimensions. The matched
character block is centered within the existing oversized LCD, preserving the
approved faceplate/bezel dimensions. Actual editor/rack PNGs verify the result; see
[the completed step](stage1-mute-input.md).

## Live controls implemented in 0.0.17

All six buttons now drive the native firmware, with live LCD/CGRAM and Part/Edit
LED snapshots. The approved geometry and D20 font metrics above are retained.
Historical inert-control limitations above describe earlier builds. See
[panel/patch use and acceptance](panel-patches.md). The slots became interactive in a later build. See [PCM card setup](pcm-card-inventory.md#insert-or-remove-a-card).

## LCD contrast and build information

The development build adds **Config → LCD contrast**. Choose 50% to 100% in five-point steps. The original display uses 90%. The preference is saved beside the ROM location settings and applies to newly opened windows. It leaves firmware settings, patches and DAW state unchanged.

Open **Tools → About** for the application version, build identifier, selected firmware and links to GitHub and licensing information. A local build can show a commit with a dirty suffix when there are uncommitted changes. A source archive without Git metadata shows “source”.
