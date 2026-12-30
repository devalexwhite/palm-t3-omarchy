"""Build a matched Palm database, card folder and offline installation kit."""

from pathlib import Path
from zipfile import ZipFile, ZipInfo, ZIP_DEFLATED
import hashlib
import struct
import shutil

dist = Path("dist")
base = Path("build/sd/PalmT3Omarchy")
prc = dist / "PalmT3Omarchy.prc"
card = dist / "PalmT3Omarchy-SD.zip"
kit = dist / "PalmT3Omarchy-kit.zip"
# Palm database creation and modification timestamps use the 1904 epoch.
data = bytearray(prc.read_bytes())
struct.pack_into(">II", data, 36, *[1782864000 + 2082844800] * 2)
prc.write_bytes(data)


def add(z, name, data=b""):
    info = ZipInfo(name, (2026, 7, 1, 0, 0, 0))
    info.external_attr = (0o40755 << 16 | 16) if name.endswith("/") else 0o100644 << 16
    z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)


with ZipFile(card, "w") as z:
    for name in (
        "",
        "boot/",
        "system/",
        "config/",
        "home/",
        "home/Documents/",
        "home/Notes/",
        "boot/zImage",
        "boot/initramfs.gz",
        "boot/manifest.txt",
        "system/rootfs.squashfs",
        "home/README.txt",
        "home/Notes/desk.txt",
    ):
        add(
            z,
            base.name + "/" + name,
            b"" if not name or name.endswith("/") else (base / name).read_bytes(),
        )

files = [prc, card]
for src in ("docs/INSTALL.md", "docs/RECOVERY.md", "docs/musl-COPYRIGHT", "COPYING"):
    files.append(Path(shutil.copy(src, dist)))
sums = dist / "SHA256SUMS"
sums.write_text(
    "".join(
        hashlib.sha256(p.read_bytes()).hexdigest() + "  " + p.name + "\n" for p in files
    )
)
with ZipFile(kit, "w") as z:
    for p in files + [sums]:
        add(z, p.name, p.read_bytes())
for p in (prc, card, kit):
    print(p, p.stat().st_size, "bytes", hashlib.sha256(p.read_bytes()).hexdigest())
