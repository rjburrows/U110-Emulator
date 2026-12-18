# Playing the U-110

![U-110 front panel with the Ac.Piano patch selected](images/u110-panel.png)

## First sound

1. [Install the emulator](installation.md) and open Standalone, or insert the AU or VST3 on an instrument track. Logic Pro uses the AU.
2. Choose **Config → ROM folder**. Select the folder containing [one program ROM and four wave ROMs](installation.md#rom-selection). You can leave all four PCM card slots empty.
3. Wait for **U110 Ready**. With **Initialised Memory**, the LCD shows **P-01:Ac.Piano**. Press **Audition** or play middle C on MIDI channel 1. A restored project or session may open on a different patch.
4. In Play mode, use **INC** and **DEC** to explore the 64 patch locations. If Audition works but your keyboard is silent, check the [MIDI input and receive channel](troubleshooting.md).

For a keyboard, audio interface or saved session, follow [Standalone setup](standalone.md). A factory bank is separate from the firmware. [Load your own bank](midi-and-sysex.md) if the initialized sounds differ from what you expect.

## Using the front panel

**Config → Zoom** scales the panel and menus from 75% to 250%. Escape closes the settings window. Use **EDIT/EXIT** to leave a menu on the instrument LCD.

| Control | What it does |
| --- | --- |
| EDIT/EXIT | Opens the mode menu and backs out one level. The red EDIT light stays on while editing. |
| ◀ and ▶ | Move between menus, parameters or parts. |
| DEC/CANCEL and INC/ENTER | Change a value or cancel and confirm a choice, depending on the display. |
| PART/JUMP | In a part editor, press once to light PART and select parts with the arrows. Press again to return to parameter selection. |
| MIDI MESSAGE | Flashes for incoming activity and Audition. A flash alone cannot confirm a patch write. |
| VOLUME | Adjusts the Mix. Independent dry outputs have their own levels in the DAW. |

To recall an assigned Page Mark, Command-click **PART/JUMP** on macOS or Ctrl-click it on Windows. The blue outline means the button is held. Click an arrow, **DEC** or **INC** normally to complete the combination. Repeat the modified click to cancel. Only **PART/JUMP** can be held this way.

## Editing and writing a patch

A patch holds settings for up to six parts. To change one sound, press **EDIT**, select **PATCH** with the arrows and press **ENTER**. Choose **PART → BAS**. Use **PART** and the arrows to select a part, then press **PART** again. Select a parameter and use **DEC** or **INC** to change its value.

- **BAS** sets the tone, voice group, receive channel and key range.
- **LEVL** sets the part level and envelope. **PIT** adjusts pitch. **LFO** controls modulation.
- **COMMON** holds settings shared by the patch, including output mode.

**Write your edits before selecting another patch.** Saving a DAW project preserves temporary edits, but selecting another U-110 patch can replace them.

1. Back up any sounds you want to keep. Choose **PATCH → WRT → MEM.PROTECT** and use **DEC** to set it to **OFF**.
2. Return to **WRT**, select **WRITE** and check the destination. Press **ENTER** to confirm the destination and again to write.
3. Wait for **Write Complete**, restore memory protection if desired, then use **EDIT/EXIT** to return to Play. Recall the patch to check the result.

## Six parts in one DAW instance

For a two-part arrangement, create two MIDI tracks feeding the same instance. Set the first track to channel 1 and the second to channel 2. In **PATCH → PART → BAS**, give two active parts those receive channels and choose their tones. Each needs a voice group and a key range that includes the notes you play. Repeat for up to six parts.

To layer sounds, use the same receive channel on two parts. For a split, give them different key ranges. The factory global control channel is 16. Program Change values 0–63 on that channel recall complete patches 1–64.

## Recording separate outputs

1. Load the multi-output instrument. In Logic Pro choose **Multi-Output (7xStereo)** and create aux channel strips for the outputs you need.
2. In **PATCH → COMMON → OUT**, select a dry mode (1–20 or an even number from 22–50). Set each part’s **OUTPUT ASGN** for the chosen mode.
3. Enable the corresponding **Multi Out** buses in the host. Play one part at a time to check the routing. Each Logic aux pair carries the same mono signal on both sides.

The six outputs follow firmware assignments. Part 1 need not use output 1. Mix still contains every part, so mute Mix while listening exclusively to the individual outputs. Odd modes 21–49 play through Mix only. See [output routing and effects limits](host-multi-output.md).

## Effects and output routing

Use a dry mode for separate outputs. Effects modes use Mix only. Audible chorus and tremolo remain incomplete. Check [output routing](host-multi-output.md) before comparing a patch with hardware.

## PCM cards

Right-click an empty slot or open **Config → PCM cards** and select its row. Choose **Insert PCM card** and select a recognized 512 KiB image. After the card check, the LCD returns to the current page. In **PATCH → PART → BAS**, select **Tone Media** by library number, then **Tone Number**. The library number stays the same in any slot.

Right-click the slot and choose **Remove PCM card** to eject it. A given image can occupy only one slot. Projects and defaults remember the image location, so keep the original file available. See [supported cards and recovery](pcm-cards.md).

## Moving sounds and saving your setup

- To load a bank, capture a dump or connect a patch editor, follow [MIDI and SysEx](midi-and-sysex.md).
- To give new instances a starting bank, choose **Config → Save Current State as Default**. A separate default is kept for each firmware version.
- Standalone normally resumes the last session. Select **On launch: Use startup default** to change that behavior. Opening a saved project restores its own settings. See [startup and recall](startup-defaults.md).
- **Warm boot** restarts the firmware with the current sound memory. **Cold boot** initializes sound memory and discards unsaved edits in this instance. Save your sounds before using it.

[Get help](troubleshooting.md) · [Preview notes](preview-notes.md) · [Documentation](README.md)
