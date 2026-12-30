<img src="assets/icon.svg" width="64" height="64" alt="">

# Palm T3 Omarchy

Experimental Linux distribution and native RGB565 tiling desktop for the **Palm Tungsten T3** (Intel XScale PXA255/PXA26x, 64 MiB RAM, 320×480 stretch display).

> **Warning:** Booting Linux overwrites volatile Palm OS RAM, erasing installed apps, settings, and personal data. Returning to Palm OS requires a reset and restoring from a HotSync backup. Physical T3 testing has not yet been completed; see [docs/INSTALL.md](docs/INSTALL.md) and [docs/RECOVERY.md](docs/RECOVERY.md) before testing on hardware.

## Deliverables

Running `make` builds deterministic, reproducible release artifacts in `dist/`:

- `dist/PalmT3Omarchy.prc` — HotSync Palm OS launcher (Cocoboot-based ARM handoff with `Arz1` device check, backup warning, and CRC-32 verification of every SD payload before handoff)
- `dist/PalmT3Omarchy-SD.zip` — Prepared `PalmT3Omarchy/` SD card tree containing `boot/zImage`, `boot/initramfs.gz`, `boot/manifest.txt`, `system/rootfs.squashfs`, and writable `home/` (`Documents/`, `Notes/`)
- `dist/PalmT3Omarchy-kit.zip` — Complete offline install bundle with `INSTALL.md`, `RECOVERY.md`, licenses, and `SHA256SUMS`

## Desktop

Native C framebuffer shell (`gui/desktop.c`, `gui/term.c`) using the Tokyo Liftoff palette adapted to RGB565:

- **Terminal** — PTY-backed BusyBox ARMv5TE shell with ANSI colors and scrollback
- **Files** — SD directory navigation, text preview, copy, rename, and delete
- **Notes** — Persistent auto-saving note editor (`home/Notes/desk.txt`)
- **Controls** — 5-way navigator, Voice (Super/Menu), app buttons, calibrated stylus, on-screen keyboard, and live 320×480 (open) / 320×320 (closed) slider reflow

### Emulated Tungsten T3 Captures (`uARM`)

| Open (320×480) | Keyboard + Notes | Closed (320×320) | Menu + Battery |
|---|---|---|---|
| ![Open](docs/screens/open.png) | ![Notes](docs/screens/notes.png) | ![Closed](docs/screens/closed.png) | ![Menu](docs/screens/menu.png) |

## Build & Verification

```sh
make research   # Fetch pinned sources and verify PalmDB t3.zip inventory against docs/archive.txt
make            # Build kernel, musl, BusyBox, desktop, SquashFS, PRC launcher, and dist/ packages
make test       # Verify PRC/SD/kit integrity, checksums, and host desktop unit tests
make emulator   # Boot the shipped PRC ARM handoff + SD image in uARM and verify LCD, input, and SD writes
```

## Documentation

- [docs/INSTALL.md](docs/INSTALL.md) — Preparation, HotSync installation, and controls
- [docs/RECOVERY.md](docs/RECOVERY.md) — Boot failure recovery and USB serial diagnostics
- [docs/archive.txt](docs/archive.txt) — Verified PalmDB `t3.zip` inventory and recovered kernel metadata
