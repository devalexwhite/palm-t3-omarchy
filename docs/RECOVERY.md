# Recovery and boot checks

**Expect an empty Palm after any Linux boot attempt.** Keep a verified backup off the handheld. A reset alone cannot restore RAM.

- **Launcher error before handoff** — Confirm the model and card path. Copy the entire matching folder again, check free handheld memory and use a writable FAT16 card. If the launcher reports an ARM handoff error, reset before retrying.
- **Blank LCD or hang** — Keep power stable and allow time for startup. Note the last visible message and whether the USB device enumerates. If unresponsive, press and release the rear reset button with the stylus. Do not hold Power or use a ROM flashing tool. A forced reset can corrupt the SD filesystem.
- **RAM only** — The recovery desktop runs entirely from the initramfs. Nothing saved here survives reset. In Terminal, check `dmesg`, `cat /proc/partitions`, `mount` and `ls /sd`. A missing card, bad checksum or failed SquashFS mount triggers recovery. Choose Restart Palm before inspecting the card on a computer.
- **Touch is inaccurate** — Use Voice, arrows and center to calibrate with the slider open. If necessary, remove home/.pen on the computer after shutdown.
- **Back in Palm OS** — Follow setup and restore from the saved pre-Linux backup using your original Palm Desktop profile or backup software. Avoid syncing the empty device over the only backup. The launcher may need to be reinstalled.

Optional USB diagnostics start after init reaches the desktop or recovery. Close HotSync first. Look for USB ID 0525:a4a6 on a Linux host with the generic USB serial driver. If a ttyUSB device appears, read that device with a serial terminal. The boot log repeats about every 30 seconds. No shell is exported. Lack of a USB log gives no evidence about early boot. A standard HotSync cable does not expose the hardware debug UART.
