<div align="center">

<img src="assets/icon.svg" width="72" height="72" alt="Palm T3 Omarchy">

# Palm T3 Omarchy

**A real ARM Linux kernel and native RGB565 tiling desktop for the 2003 Palm Tungsten T3.**

*HotSync a 13 KB Palm OS launcher. Drop a 1 MB folder on an SD card. Boot straight into a Tokyo Liftoff tiling desktop—no GPU, no ROM flashing, no desktop companion.*

<p>
  <img src="https://img.shields.io/badge/Hardware-Palm%20Tungsten%20T3-7aa2f7?style=flat-square" alt="Palm Tungsten T3">
  <img src="https://img.shields.io/badge/CPU-Intel%20XScale%20PXA255%20400MHz-9ece6a?style=flat-square" alt="Intel XScale PXA255">
  <img src="https://img.shields.io/badge/Kernel-Linux%202.6.21%20ARMv5TE-bb9af7?style=flat-square" alt="Linux 2.6.21 ARMv5TE">
  <img src="https://img.shields.io/badge/Display-320%C3%97480%20%2F%20320%C3%97320%20RGB565-e0af68?style=flat-square" alt="320x480 / 320x320 RGB565">
  <img src="https://img.shields.io/badge/License-GPL--2.0-414868?style=flat-square" alt="GPL-2.0">
</p>

<br>

<table>
  <tr>
    <td align="center"><img src="docs/screens/open.png" width="200" alt="Open 320x480 desktop"><br><sub><b>Open Slider (320×480)</b></sub></td>
    <td align="center"><img src="docs/screens/terminal.png" width="200" alt="Terminal executing uname via on-screen keyboard"><br><sub><b>Live ARM Shell</b></sub></td>
    <td align="center"><img src="docs/screens/notes.png" width="200" alt="Notes editor with on-screen keyboard"><br><sub><b>Touch Keyboard + SD Notes</b></sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screens/closed.png" width="200" alt="Closed 320x320 slider reflow"><br><sub><b>Closed Slider (320×320)</b></sub></td>
    <td align="center"><img src="docs/screens/menu.png" width="200" alt="Centered Omarchy menu with live battery voltage"><br><sub><b>Launcher Menu + Battery</b></sub></td>
    <td align="center"><img src="docs/screens/focus.png" width="200" alt="Focus moved to Files tile via Super chord"><br><sub><b>Super + D-pad Focus</b></sub></td>
  </tr>
</table>

<sub>Real RGB565 framebuffer captures rendered by the shipped ARMv5TE Linux kernel and desktop. Verified booting on physical Palm Tungsten T3 hardware.</sub>

</div>

---

## Highlights

- **Real Linux on 2003 pocket silicon** — Boots `Linux 2.6.21-hnd3-tt3-omarchy` (built from pinned Hack&Dev T3 sources) on the Tungsten T3's 400 MHz Intel XScale PXA255/26x and 64 MiB SDRAM.
- **Native HotSync installation** — `PalmT3Omarchy.prc` is a **13 KB** Palm OS 5 application with an `Arz1` hardware check, backup confirmation dialog, full CRC-32 payload verification, and scatter-gather 32 KiB dynamic-heap loading that works even on heavily fragmented handhelds.
- **Zero-GPU RGB565 tiling shell** — A ~1,300-line static C framebuffer desktop (`gui/desktop.c`, `gui/term.c`) inspired by [OmaBerry](https://github.com/EazyLee30/omaberry) and styled in [Tokyo Liftoff](https://github.com/tcballard/omarchy-theme-tokyo-liftoff): thin blue focus borders, no titlebars, no permanent status bar, dirty-scanline blitting, and instant reflow when you slide the screen open (320×480) or closed (320×320).
- **Three built-in tiles** — Real PTY-backed **Terminal** (BusyBox + musl with ANSI colors and scrollback), **Files** (SD browsing, text preview, copy/rename/delete), and **Notes** (auto-saving persistent editor backed by FAT16 on the SD card).
- **Bit-for-bit reproducible builds & full emulation** — One `make` command fetches SHA-256–pinned toolchains and sources, cross-compiles everything, builds the PRC + SD zip + install kit, and verifies the real PRC ARM handoff and Winbond W86L488 SD controller inside a patched [uARM](https://github.com/uARM-Palm/uARM) emulator.

---

## Architecture & Boot Chain

```text
Palm OS 5.2.1 (Tungsten T3, Arz1)
 └─ PalmT3Omarchy.prc (m68k front end + ARMv5 native resource)
     ├─ Checks Arz1 device ID & requires backup confirmation
     ├─ Verifies exact size + CRC-32 of all 4 SD files before handoff
     ├─ Streams zImage (828 KB) + initramfs.gz (213 KB) into 32 KiB dynamic-heap chunks
     ├─ Identity-maps pure-ASM trampoline, cleans XScale 32 KiB D-cache, disables MMU
     └─ Reassembles zImage + initramfs in clash-free SDRAM, writes ATAGs, jumps to Linux
         └─ Linux 2.6.21-hnd3-tt3-omarchy (PXA255, mach ID 829)
             ├─ Initializes PXA RGB565 LCD, TSC2101 touch/battery, T3 buttons/slider, W86L488 SD
             ├─ Mounts FAT16 SD (/sd/PalmT3Omarchy), verifies boot/manifest.txt SHA-256
             ├─ Loop-mounts read-only system/rootfs.squashfs (44 KB) + writable home/ on SD
             └─ Launches /system/bin/omarchy (static ARMv5TE musl binary)
```

> [!WARNING]
> **Booting Linux erases volatile Palm OS RAM**, including installed apps, settings, and personal data. The ROM is untouched; returning to Palm OS requires a rear soft reset and restoring from a HotSync backup. Always back up your T3 first—see [docs/INSTALL.md](docs/INSTALL.md) and [docs/RECOVERY.md](docs/RECOVERY.md).

---

## Hardware Controls

The side **Voice Recorder** button acts as **Super** (tap for menu, hold for chords). Every action is also accessible with the stylus via the top-left 3-pane tile icon.

| Control | Action |
|---|---|
| **Tap Voice** / top-left icon / hold Center | Toggle Omarchy launcher menu (shows live battery mV) |
| **Voice + D-pad** | Move focus between tiles |
| **Voice + Center** | Open a second Terminal tile |
| **Calendar** *(or Voice + Calendar)* | Focus **Files** |
| **Contacts** *(or Voice + Contacts)* | Rotate horizontal / vertical split |
| **Memo** *(or Voice + Memo)* | Focus **Notes** |
| **Tasks** *(or Voice + Tasks)* | Toggle fullscreen tile |
| **Slider Open / Closed** | Live 320×480 ↔ 320×320 layout reflow |
| **Stylus tap** | Focus tile, open on-screen keyboard, scroll terminal right-edge, select/open files |

---

## Quick Start (Physical Tungsten T3)

1. **Back up your T3** with HotSync and keep a copy safe off the handheld.
2. Build the release kit (`make`) or download `PalmT3Omarchy-kit.zip` and verify `sha256sum -c SHA256SUMS`.
3. Extract `PalmT3Omarchy-SD.zip` to the root of a spare FAT16 standard-capacity SD card (≤ 2 GB) so `/PalmT3Omarchy/boot/zImage` exists.
4. HotSync `PalmT3Omarchy.prc` to handheld memory via your standard USB cradle or cable.
5. Insert the SD card, open the slider, launch **Omarchy**, and tap **Boot Linux**.

Full instructions and troubleshooting (including USB gadget serial boot logs on `0525:a4a6` and RAM-only recovery mode) are in [docs/INSTALL.md](docs/INSTALL.md) and [docs/RECOVERY.md](docs/RECOVERY.md).

---

## Build & Emulation

Requires a Linux x86_64 host with standard build tools (`gcc`, `make`, `python3`, `curl`, `bsdtar`, `dosfstools`, `imagemagick`, `SDL2`). All cross-compilers (`arm-linux-gnueabi`, `m68k-palmos`, `arm-palmos`, `pilrc`), Palm OS SDK headers, musl, BusyBox, SquashFS, Linux, Cocoboot, and uARM sources are fetched and SHA-256 verified automatically.

```sh
make            # Build kernel, musl, BusyBox, desktop, SquashFS, PRC launcher, and dist/ packages
make test       # Verify PRC/SD/kit integrity, checksums, and host GUI unit tests
make emulator   # Boot the shipped PRC ARM handoff + scattered chunks + SD image in uARM
make remote     # Launch interactive browser bridge for the emulated T3 (default http://127.0.0.1:8733)
make research   # Verify the pinned PalmDB t3.zip archive inventory against docs/archive.txt
```

### Release Artifacts (`dist/`)

| File | Size | Purpose |
|---|---|---|
| `PalmT3Omarchy.prc` | ~13 KB | HotSync Palm OS launcher + ARMv5 handoff |
| `PalmT3Omarchy-SD.zip` | ~1.03 MB | Prepared `/PalmT3Omarchy/` SD card folder (`zImage`, `initramfs.gz`, `rootfs.squashfs`, `home/`) |
| `PalmT3Omarchy-kit.zip` | ~1.05 MB | Complete offline install bundle with `INSTALL.md`, `RECOVERY.md`, licenses, and `SHA256SUMS` |

---

## Repository Layout

```text
palm-t3-omarchy/
├── bootloader/   Palm OS m68k launcher, Cocoboot ARMv5 handoff & XScale MMU-off patch
├── kernel/       Tungsten T3 board descriptor (palmt3.c), kernel config & driver fixes
├── rootfs/       BusyBox applet list, initramfs /init, recovery fallback & starter home/
├── gui/          Native C RGB565 tiling desktop, PTY terminal emulator & Tokyo Liftoff art
├── tools/        Reproducible fetch/build/packaging scripts, uARM patches & HTTP remote bridge
├── tests/        PRC/SD/kit integrity verifier & host GUI/PTY/file-ops test suite
├── docs/         INSTALL.md, RECOVERY.md, PalmDB archive inventory & LCD screenshots
└── assets/       Project icon
```

## Credits & License

Built on the shoulders of the Palm Linux community: [Hack&Dev `linux-hnd`](https://github.com/hackndev/linux-hnd) and [Cocoboot](https://github.com/hackndev/cocoboot), [PalmDB](https://palmdb.net/app/palm-linux), [uARM](https://github.com/uARM-Palm/uARM), [musl](https://musl.libc.org/), [BusyBox](https://busybox.net/), [OmaBerry](https://github.com/EazyLee30/omaberry), and [Tokyo Liftoff](https://github.com/tcballard/omarchy-theme-tokyo-liftoff).

Licensed under the **GPL-2.0** (see [COPYING](COPYING) and [docs/musl-COPYRIGHT](docs/musl-COPYRIGHT)).
