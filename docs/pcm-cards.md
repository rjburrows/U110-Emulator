# PCM cards

All four slots are optional. The four internal wave ROMs are required regardless of which cards you insert. See [the card inventory](pcm-card-inventory.md) for tested libraries and compatibility limits.

## Image formats

Use a raw `.bin` or `.rom` file. Roland cards are 512 KiB. Only the identified 128 KiB Musitronics Akkordeon dump is accepted at the smaller size. Extract ZIP archives first. The loader checks the standard layout first, then tries reversing address bits A8 through A15 within each 64 KiB bank. It accepts only recognized card images. Conversion happens in memory and leaves the original file unchanged.

**Tools → Diagnostics** shows the detected layout for each assigned slot. Both layouts give the same card fingerprint, so inserting another copy in a different slot counts as a duplicate. Keep the selected file at its original location for session recall.

## Supported libraries

The 15 SN-U110 cards use Tone Media 01 through 15. Four additional cards use these firmware numbers.

| Library | Tone Media | Test file stem |
| --- | --- | --- |
| SN-SPLA-01 Sound Elements Vol. 1 | 01 | `sn-spla-01` |
| Musitronics Akkordeon | 25 | `musitronics_akkordeon` |
| SN-MV30-02 Orchestral | 30 | `sn-mv30-02` |
| SN-MV30-01 Rhythm Section | 31 | `sn-mv30-01` |

SN-SPLA-01 and SN-U110-01 share Tone Media 01. Replace the card in the same slot or remove it first. Trying to mount both leaves the original assignment unchanged. If a saved configuration contains both, the lowest numbered slot wins. Check your patch after swapping these libraries because the same tone number selects different sounds.

The emulator mirrors the verified Akkordeon dump across the card address space. Sample playback passed in software. Physical hardware equivalence remains unverified.

## Insert or remove a card

1. Right-click a slot or select its row under **Config → PCM cards**. Choose **Insert PCM card** and select an authorized raw `.bin` or `.rom` image.
2. Wait for **Checking card...** to clear. Under **PATCH → PART → BAS**, select **Tone Media** by library number, then **Tone Number**. The library number stays the same if you move a card.
3. Play the part, then [write your patch](user-guide.md#editing-and-writing-a-patch). To eject a card, right-click its slot and choose **Remove PCM card**.

## Recovery

Projects and defaults refer to external images. Reinsert a moved file in its original slot. If the emulator reports a duplicate, remove the original assignment before moving it. Renaming the file does not create a second card. For **Illegal CARD**, check the [supported images](pcm-card-inventory.md#insert-or-remove-a-card).

[Config and defaults](startup-defaults.md) · [Troubleshooting](troubleshooting.md)


## Optional library test

Set `U110_TEST_ROM_DIR` and `U110_TEST_CARD_DIR` when configuring CMake with testing enabled. Supply paired files named `sn-u110-01.bin` and `sn-u110-01.rom` through number 15, one in each layout. Include both extensions for the four file stems listed above. Run `ctest -R card_library` in the build directory. The test checks both layouts, saved fingerprints, simultaneous cards, sample playback and removal. It samples one tone per library and does not establish complete hardware equivalence.

## Checking a bank

In the development build, load the bank and open **Tools → Check Patch Cards**. Expand an unavailable Tone Media number to see the stored patches that reference it. The report reads the six parts of each of the 64 stored patches. It includes muted parts. Unsaved temporary edits and whether a particular note will sound are outside this check. Media 01 can refer to either of the two libraries sharing that firmware number.

If a referenced image moved, open **Config → Locate Missing Files**. Recover the ROM folder first if necessary, then choose a missing slot and select the original image. The loader checks the saved identity and SHA-256 after normalising the card layout. A different image leaves the original reference in place. Repeat for each missing slot. To deliberately change libraries, use **Insert PCM card** instead. A patch can refer to a library that was never inserted. In that case insert it in a free slot.
