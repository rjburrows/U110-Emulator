# PCM card inventory

Two 512 KiB card images were verified privately. U-220 wave ROMs
4 and 5 match the current MAME catalogue entries for SN-U110-08 and SN-U110-09
by size, CRC32 and SHA-1. Both can be used without conversion in the U-110 emulator. Roland lists both sound libraries as built into the U-220's internal
ROM. [MAME U-110 PCM card catalogue](https://raw.githubusercontent.com/mamedev/mame/master/hash/u110_card.xml)
and [Roland SN-U110 catalogue](https://support.roland.com/hc/en-us/articles/201942119-SN-U110-Series-Sound-Cards).

| Card | Sound library | Private validation result |
| --- | --- | --- |
| SN-U110-01 | Pipe Organs and Harpsichords | Not found |
| SN-U110-02 | Latin and FX Percussion | Not found |
| SN-U110-03 | Ethnic | Not found |
| SN-U110-04 | Electric Grand Pianos and Clavi | Not found |
| SN-U110-05 | Orchestra Strings | Not found |
| SN-U110-06 | Orchestra Winds | Not found |
| SN-U110-07 | Electric Guitars | Not found |
| SN-U110-08 | Synthesizers | Verified card-ROM identity; U-220 dump |
| SN-U110-09 | Guitar and Keyboards | Verified card-ROM identity; U-220 dump |
| SN-U110-10 | Rock and Electronic Drums | Not found |
| SN-U110-11 | Sound Effects | Not found |
| SN-U110-12 | Trombones and Saxes | Not found |
| SN-U110-13 | Super Strings | Not found |
| SN-U110-14 | Super Acoustic Guitars | Not found |
| SN-U110-15 | Super Brass | Not found |

The original inspection and hashes are recorded in
`references/wave-rom-inspection.json` and `references/pcm-card-inventory.json`.
The probe reads the original files directly and keeps them external.

## All six wave-ROM files inspected

Every file whose name contains `waverom` is 524,288 bytes (512 KiB):

| Filename | Classification | Current use |
| --- | --- | --- |
| `roland_t110_u110_u220_waverom0.bin` | Internal ROM | Already part of built-in U-110 wave map |
| `roland_t110_u110_u220_waverom1.bin` | Internal ROM | Already part of built-in U-110 wave map |
| `roland_t110_u110_u220_waverom2.bin` | Internal ROM | Already part of built-in U-110 wave map |
| `roland_t110_u110_u220_waverom3.bin` | Internal ROM | Already part of built-in U-110 wave map |
| `roland_u220_waverom4_(sn-u110-08).bin` | SN-U110-08 | Accepted as a U-110 card image |
| `roland_u220_waverom5_(sn-u110-09).bin` | SN-U110-09 | Accepted as a U-110 card image |

## Insert or remove a card

Right-click one of the four front-panel slots and choose **Insert PCM card**,
or select the corresponding row under **Config > PCM cards**. Select a
recognized 512 KiB SN-U110 `.bin` or `.rom` image. The inserted card shows its
number on the panel and its library name in both menus. The same slot menu
offers **Remove PCM card**. Choosing another image replaces the current card.

The LCD briefly shows **Checking card...** during insertion and returns to the
current screen. An invalid image shows **Illegal CARD** and an explanatory
dialog. Selecting the same image under a different filename still counts as a
duplicate. Inserting a duplicate reports the occupied slot. Projects saved
with duplicate assignments keep the first slot for that image.

Removing a card also stays on the current screen. Select the **Tone Media** and **Tone Number** for a part using the regular U-110
patch editor. The media number identifies the library regardless of the socket.
Use the original firmware's patch write and recall commands.

DAW projects and the standalone last session save each slot's external path
and image fingerprint. New instances use the shared base ROM folder and start with empty slots unless a [user default](startup-defaults.md) supplies card references. If a file is moved or changed, its saved slot
shows as unavailable and other valid cards still load. Active instances share
validated raw and decoded card banks by image hash, regardless of slot. Use **Insert PCM card**
to locate the file again. ROMs remain external to the saved state.

The card catalogue recognizes the raw SN-U110-01 through SN-U110-15 image
identities published by MAME. Software playback was verified with the
available SN-U110-08 and SN-U110-09 images.

## Offline prototype

Build and run the probe from the project root. Pass the U-110 ROM folder and
the exact paths to both card files. File extensions and basenames can vary
because the probe verifies the size and SHA-256 of the supplied bytes.

```sh
cmake -S . -B build-card
cmake --build build-card --target u110_card_probe
build-card/u110_card_probe "$rom_dir" "$card08_file" "$card09_file"
```

The probe checks each card in all four sockets, uses the firmware's part editor
to select card media and tone, and checks that MIDI playback uses the card's
PCM bank and reaches silence after note-off. It also exercises both cards
mounted together and uses the firmware's patch write and recall operations.
The probe mounts cards before boot and requires local ROM files.
