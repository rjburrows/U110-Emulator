# Installation and ROM requirements

[macOS](#install-on-macos) · [Windows](#windows-x64-preview) · [Verify download](#verify-a-download) · [Required files](#rom-selection) · [First launch](#first-launch) · [Updates and removal](#updates-and-uninstallation)

Download the [preview archive](../README.md#availability) and extract it. Choose the installer or the manual ZIP for your platform. Keep the files together for offline links. In packages built with these guides, open **Documentation/Guides.md**. In earlier builds look for the user guide under **Documentation/Source/docs**.

## Verify a download

Both installers are unsigned. Verify the package before opening it. Use a trusted build and check the downloaded file against its platform’s SHA-256 manifest. On macOS run `shasum -a 256 "installer.pkg"`, or in Windows PowerShell run `Get-FileHash .\installer.exe -Algorithm SHA256`. Substitute the actual filename. If the digest differs, stop and obtain a fresh copy.

## Install on macOS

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
The local build uses an ad hoc signature. It has no Apple notarization.
If macOS blocks it, verify the source and build locally. Keep system protections enabled.

## Windows x64 preview

The x64 installer requires Windows 10 build 14393 or later and administrator access. Check your DAW and driver requirements separately. Close your DAW and Standalone before installing. The Windows build passed automated tests. Installation and DAW testing on Windows are pending.

- **Installer** — Run the file ending in `-Setup.exe`. Choose Standalone, VST3 or both. Confirm the VST3 folder your DAW scans. The Start menu group includes **Installation instructions**.
- **Manual ZIP** — Extract the standalone executable to an application folder. Copy the entire `U-110 Emulator.vst3` folder to `C:\Program Files\Common Files\VST3` or another folder scanned by your host. Rescan plug-ins.

## ROM selection

Place one U-110 program ROM and all four internal wave ROMs in the same folder.
Supported firmware versions are 2.03 (`roland_u110_pgm_(15179960).bin`) and
2.00 (`U110v200.BIN`). With one version present, **Config** shows its number.
With both, you can choose a version. The default is 2.03 and the project saves your choice.

- **Folder scan** checks up to 128 `.bin` or `.rom` files in the selected folder, ignoring capitalization and skipping subfolders. Each file must be 512 KiB or smaller.
- **File recognition** uses size and SHA-256. Renamed files work if their contents match. A file with an expected name but incorrect contents stops the scan.
- **Duplicates** of the same firmware count once. Duplicate wave images or missing required images prevent startup. U-220 firmware and optional card images cannot replace required ROMs.



Choose **one** firmware row and **all four** wave rows.

| Role | Reference filename | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| 2.03 | `roland_u110_pgm_(15179960).bin` | 65536 | `b9e60aaf39ccaf5032855ca00344561830f332b1b1fca3fc986743cd31c0409a` |
| 2.00 | `U110v200.BIN` | 65536 | `6e38724cd66a86fc8116042e5ac1b373cd2a4360ac086cce05e70b645e8ace4e` |
| wave0 | `roland_t110_u110_u220_waverom0.bin` | 524288 | `45b9985957fb2109759c2358dac41c9f451f2da48f0a0ccbe2f39c597d748617` |
| wave1 | `roland_t110_u110_u220_waverom1.bin` | 524288 | `c9511904c41823ce024629892be56bd9b2ffaf1c774a13521642add0e92b9762` |
| wave2 | `roland_t110_u110_u220_waverom2.bin` | 524288 | `b5fe5ab6844f9f5d2131bae77f4741aafc62386174a6aec8d1cf22433f4d5036` |
| wave3 | `roland_t110_u110_u220_waverom3.bin` | 524288 | `38863ca237af77ede27f26b6f8bb53c10477939d796c7306fd900ae124f60aa9` |

## First launch

For keyboard input and audio device selection, see [Standalone](standalone.md).

1. Start Standalone and choose **Config**. Select the folder containing at least one supported firmware image and all four wave ROMs.
2. Wait for **U110 Ready** and press **Audition**. Initialized memory can differ from a factory bank.
3. Optionally load your own bank and [save a starting state](startup-defaults.md).
4. Restart your DAW and select MIDI Vintage → U-110 Emulator. In Logic use the AU and choose stereo or [multi-output](host-multi-output.md). Use [IAC for recorded SysEx](midi-and-sysex.md). Keep input and return routes separate.

Optional [PCM cards](pcm-card-inventory.md) use four slots. Right-click a slot to insert or remove a raw image. Extract archives before selecting a recognized .bin or .rom image. Both supported layouts are detected automatically. Keep external images in place for project recall.

## Updates and uninstallation

Before changing computers or upgrading, [back up your settings and media](startup-defaults.md#backing-up-your-settings).

Quit Standalone and all DAWs. Back up projects and banks before changing installations. Keep your ROMs, card images, user defaults and preferences. They are separate from the software.

### Update

Use the same installation method and destinations. The macOS installer replaces selected bundles at their fixed system locations. On Windows confirm the previous app and VST3 destinations. Verify the version in Tools, the remembered ROM directory and the startup default. For a manual update, replace each whole bundle or application. If switching methods, move the previous copies outside the folders your host scans. Reopen your DAW and check a copy of a saved project.

### Roll back to an earlier release

1. Quit Standalone and the DAW. Keep the newer installer, your latest projects, bank exports, settings and external media in a separate backup. Preserve the copies you made before the upgrade.
2. Choose the previous tag from [public releases](https://github.com/rjburrows/U110-Emulator/releases). Download its installer or manual ZIP and the matching checksum file. Verify the download as described above.
3. On macOS, move the newer app and complete plug-in bundles out of the scanned locations, then install the earlier versions in the same locations. On Windows, uninstall the newer installer build first or replace the complete manual copies. Keep one copy of each format.
4. Restore a copy of the earlier settings if needed. Start Standalone, select the original firmware and confirm playback. Rescan plug-ins and open a **copy of the pre-upgrade DAW project**. Check each part, card and output before saving. Older builds can reject newer state formats.
5. If the earlier build cannot restore the sound, close without saving and reinstall the newer build. Restore the matching backup. See [state recovery](state-compatibility.md).

### Remove on macOS

In Finder, use **Go → Go to Folder** and the [installation table](#install-on-macos) to locate the copies you installed. Move only **U-110 Emulator.app**, **U-110 Emulator.component** and **U-110 Emulator.vst3** to the Trash. Remove the installed documentation folder `/Library/Application Support/U110Emulator/` if you no longer need it.

Keep `~/Library/Application Support/MIDI Vintage/U-110 Emulator/` to retain your ROM folder choice and user defaults. The leading `~` identifies your home folder.

### Remove on Windows

Open **Start → U-110 Emulator → Uninstall U-110 Emulator**. If the shortcut is hidden, open **Settings → Apps**, find **U-110 Emulator** under **Installed apps** or **Apps & features**, and choose **Uninstall**. For manual copies, remove the standalone executable and the complete U-110 VST3 folder from the locations you chose. Leave the shared VST3 folder and other instruments in place.

[User guide](user-guide.md) · [Troubleshooting](troubleshooting.md)
