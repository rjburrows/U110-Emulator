# PCM cards

All four slots are optional. The four internal wave ROMs are required regardless of which cards you insert. See [the card inventory](pcm-card-inventory.md) for tested libraries and compatibility limits.

## Insert or remove a card

1. Right-click a slot or select its row under **Config → PCM cards**. Choose **Insert PCM card** and select an authorized raw 512 KiB `.bin` or `.rom` image.
2. Wait for **Checking card...** to clear. Under **PATCH → PART → BAS**, select **Tone Media** by library number, then **Tone Number**. The library number stays the same if you move a card.
3. Play the part, then [write your patch](user-guide.md#editing-and-writing-a-patch). To eject a card, right-click its slot and choose **Remove PCM card**.

## Recovery

Projects and defaults refer to external images. Reinsert a moved file in its original slot. If the emulator reports a duplicate, remove the original assignment before moving it. Renaming the file does not create a second card. For **Illegal CARD**, check the [supported images](pcm-card-inventory.md#insert-or-remove-a-card).

[Config and defaults](startup-defaults.md) · [Troubleshooting](troubleshooting.md)
