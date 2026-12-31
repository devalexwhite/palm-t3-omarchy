"""Inspect the shipped files rather than relying on build-time headers."""

from pathlib import Path
import gzip, hashlib, struct, subprocess, zlib
from zipfile import ZipFile

dist = Path("dist")
prc = (dist / "PalMarchy.prc").read_bytes()
assert prc[:32].split(b"\0", 1)[0] == b"PalMarchy"
assert prc[60:68] == b"applOmT3" and len(prc) < 65536 and prc[33] & 1
(n,) = struct.unpack_from(">H", prc, 76)
res = [struct.unpack_from(">4sHI", prc, 78 + i * 10) for i in range(n)]
assert [r[2] for r in res] == sorted(set(r[2] for r in res))
for key in [(b"armc", 0), (b"code", 1), (b"Talt", 1000), (b"tAIB", 1000)]:
    assert key in [r[:2] for r in res]
assert any(
    kind == b"tAIN" and prc[offset:].startswith(b"PalMarchy\0")
    for kind, _, offset in res
)
assert b"ERASES Palm OS" in prc and b"Cancel\0Boot Linux" in prc
with ZipFile(dist / "PalMarchy-SD.zip") as z:
    assert z.testzip() is None
    base = "PalMarchy/"
    assert all(n.startswith(base) and ".." not in n for n in z.namelist())
    manifest = z.read(base + "boot/manifest.txt")
    hashes = {
        path: digest
        for digest, path in (l.split() for l in manifest.decode().splitlines())
    }
    assert set(hashes) == {"boot/zImage", "boot/initramfs.gz", "system/rootfs.squashfs"}
    for path in [*hashes, "boot/manifest.txt"]:
        data = z.read(base + path)
        if path in hashes:
            assert hashlib.sha256(data).hexdigest() == hashes[path]
        assert ("/" + base + path).encode() + b"\0" in prc
        assert struct.pack(">II", len(data), zlib.crc32(data)) in prc
    assert z.read(base + "boot/zImage")[36:40] == bytes.fromhex("18286f01")
    cpio = gzip.decompress(z.read(base + "boot/initramfs.gz"))
    assert cpio.startswith(b"070701") and b"test.img\0" not in cpio
    assert b"bin/recovery-ui\0" in cpio and b"bin/sh\0" in cpio
    assert z.read(base + "system/rootfs.squashfs")[:4] == b"hsqs"
    assert "PalMarchy/home/Documents/" in z.namelist()
    assert z.read(base + "home/Notes/desk.txt")
subprocess.run(["sha256sum", "-c", "SHA256SUMS"], cwd=dist, check=True)
with ZipFile(dist / "PalMarchy-kit.zip") as kit:
    for name in kit.namelist():
        assert kit.read(name) == (dist / name).read_bytes()
print(
    "PRC resources, embedded CRCs, kernel, initramfs, SD manifest and install kit passed"
)
