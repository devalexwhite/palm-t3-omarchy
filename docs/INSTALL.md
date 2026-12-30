# Palm T3 Omarchy • experimental hardware build

**Booting Linux erases Palm OS RAM, including installed apps, settings and personal data. A failed boot can do this too.** A reset returns to Palm OS with an empty handheld. You must restore your backup. Only use a Tungsten T3 you can erase. Physical HotSync and boot are unverified.

## Prepare

1. Back up the T3 and SD card separately. Check that you can restore all software and databases. Keep a separate copy away from the next HotSync. Stop if anything is irreplaceable.
2. Charge the T3 fully. Use a spare, writable standard-capacity SD card the T3 already reads. Prefer FAT16, a single primary partition and 2 GB or smaller. Leave at least 4 MB free. Avoid SDHC, exFAT and cards containing private data. The first test uses an old kernel, a root shell and no network.
3. Extract the kit on your computer. Check the files against SHA256SUMS. On Linux, run `sha256sum -c SHA256SUMS` in the extracted kit.
4. Extract PalmT3Omarchy-SD.zip to the card root. Check that the card contains **/PalmT3Omarchy/boot/zImage** with exactly one PalmT3Omarchy folder in the path. Keep the boot, system, config and home directories together. Eject cleanly and insert the card.
5. Add PalmT3Omarchy.prc to Palm Desktop’s Install Tool for the correct user and select handheld memory. HotSync with the normal USB cradle or cable. Always pair the launcher and SD files from one build. Never mix in Garux or old linux2ram files.

## First launch

Open the slider. Tap **Omarchy**. Choose **Cancel** first and check Palm OS still works. Only after verifying the backup, reopen it and choose **Boot Linux**. The launcher checks the model, SD files, memory allocation and ARM handoff. Boot output should appear on the LCD, followed by Terminal, Files and Notes. A RAM-only warning means the SD system did not start. See RECOVERY.md.

## Controls

- Tap the blue top-left icon, press Voice, or hold the center button for half a second and release for the menu. Press Voice again to cancel.
- Hold **Voice** as Super and press an arrow to move focus or center to open another shell. Two terminals fit. Press Calendar for Files, Contacts to rotate the split, Tasks to toggle full screen, or Memo for Notes.
- Tap a terminal to type. Shift and Ctrl affect the next character. Sym toggles punctuation. Hide returns the space to the tiles. Tap the upper or lower right edge of the terminal to scroll. Try `uname -a`, `pwd` and `free`.
- In Files tap a row to select and tap again or press center to open. Tap the path to refresh. Use the menu to copy, rename or delete a regular file. Only edit your own files in home. Altering boot or system files prevents the next launch.
- Notes saves after a short pause to home/Notes/desk.txt. Wait for the asterisk to clear. The limit is 8 KiB. Back up home before updating the card.
- For touch calibration, open the slider and choose **Calibrate pen** with Voice and the navigator. Tap both targets. Calibration is stored in home/.pen.
- Keep the card inserted. Choose **Restart Palm** and confirm, then wait for Palm OS before removing it. Restore your backup. There is no suspend or charging guarantee. Avoid leaving Linux unattended.

## Scope

The ARM/Linux portion is tested in a modified uARM model. The Palm OS front end, physical display, SD, USB, battery and keys need a hardware test. The USB cradle is for HotSync and optional late boot diagnostics. This build has no Bluetooth, Wi-Fi, agent or NOR installer.
