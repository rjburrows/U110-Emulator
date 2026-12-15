# Install on macOS

Quit the standalone app and all DAWs. Back up older copies. Choose one
installation method to avoid duplicate plug-ins.

- **Installer** — Open the universal macOS package. Use **Customize** to select
  the standalone app, AU for Logic Pro or VST3. Documentation is installed in
  `/Library/Application Support/U110Emulator/`.
- **Manual ZIP** — Extract the archive and copy each complete bundle to the
  user folder below. In Finder, choose Go → Go to Folder to open a destination.

| Bundle | Installer (all users) | Manual (current user) |
| --- | --- | --- |
| U-110 Emulator.app | `/Applications/` | `~/Applications/` |
| U-110 Emulator.component | `/Library/Audio/Plug-Ins/Components/` | `~/Library/Audio/Plug-Ins/Components/` |
| U-110 Emulator.vst3 | `/Library/Audio/Plug-Ins/VST3/` | `~/Library/Audio/Plug-Ins/VST3/` |

When switching from manual copies to the installer, move the three user
bundles to a backup folder outside the scanned locations. Leave ROMs and
preferences in place. To reinstall the same package, run it again.

All three macOS formats are universal. Each includes native Apple Silicon
(arm64) and Intel (x86_64) code. Run your DAW normally. The build targets
macOS 11 or later. Check the requirements of your DAW and drivers as well.
The local build uses an ad hoc signature. It has no Apple notarisation.
If macOS blocks it, verify the source and build locally. Keep system protections enabled.

## ROM selection

One U-110 program ROM and four internal wave ROMs are required. Config scans
only the selected folder. It accepts pinned U-110 firmware 2.03
(`roland_u110_pgm_(15179960).bin`) and 2.00 (`U110v200.BIN`). A single version
is shown as text. With both versions present, Config offers a selector,
defaults to 2.03, and saves the selected version in the project.
Identical firmware aliases count once. Each candidate is bounded to 512 KiB
and checked by size and SHA-256.
Names may change; contents establish identity. A file using an expected filename
with wrong contents fails immediately. Duplicate wave images and missing required images fail clearly. U-220 firmware is not substituted for U-110 firmware. The directory
scan is nonrecursive, considers `.bin`/`.rom` case-insensitively, and is limited to
128 candidates. Oversized candidates are rejected. Other valid-sized unmatched
images, including U-220 firmware and card images, do not satisfy a role.


Choose **one** firmware row and **all four** wave rows.

| Role | Reference filename | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| 2.03 | `roland_u110_pgm_(15179960).bin` | 65536 | `b9e60aaf39ccaf5032855ca00344561830f332b1b1fca3fc986743cd31c0409a` |
| firmware-2.00 | `U110v200.BIN` | 65536 | `6e38724cd66a86fc8116042e5ac1b373cd2a4360ac086cce05e70b645e8ace4e` |
| wave0 | `roland_t110_u110_u220_waverom0.bin` | 524288 | `45b9985957fb2109759c2358dac41c9f451f2da48f0a0ccbe2f39c597d748617` |
| wave1 | `roland_t110_u110_u220_waverom1.bin` | 524288 | `c9511904c41823ce024629892be56bd9b2ffaf1c774a13521642add0e92b9762` |
| wave2 | `roland_t110_u110_u220_waverom2.bin` | 524288 | `b5fe5ab6844f9f5d2131bae77f4741aafc62386174a6aec8d1cf22433f4d5036` |
| wave3 | `roland_t110_u110_u220_waverom3.bin` | 524288 | `38863ca237af77ede27f26b6f8bb53c10477939d796c7306fd900ae124f60aa9` |

## First launch

1. Start Standalone and choose **Config**. Select the folder containing the five files.
2. Wait for **U110 Ready** and press **Audition**. Initialised memory can differ from a factory bank.
3. Optionally load your own bank and [save a starting state](startup-defaults.md).
4. Restart your DAW and select MIDI Vintage → U-110 Emulator. In Logic use the AU and choose stereo or [multi-output](host-multi-output.md). Use [IAC for recorded SysEx](d20-menus-native-sysex.md). Keep input and return routes separate.

Optional [PCM cards](pcm-card-inventory.md) use four slots. Right-click a slot to insert or remove a raw image. The two verified 524288-byte images are SN-U110-08 Synthesizer and SN-U110-09 Guitar & Keyboards. Keep external images in place for project recall.

## Planned Windows x64 preview

Windows builds still require validation. When available, close your DAW and run
Setup.exe to choose Standalone or VST3. For manual installation, extract the
standalone executable to an application folder and copy the entire
`U-110 Emulator.vst3` folder to `C:\Program Files\Common Files\VST3` or a
folder scanned by your host. Rescan plug-ins and select your own ROM folder.
Windows does not use AU. The system installer and user copies can coexist,
so remove stale duplicates after backing them up.
