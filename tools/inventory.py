"""Recover Garux's ARM payloads without mounting or executing archive contents."""

from pathlib import Path
from zipfile import ZipFile
import hashlib, struct, zlib

out = Path("build/reference")
out.mkdir(parents=True, exist_ok=True)
archive = Path("build/dl/t3.zip")


def sha(data):
    return hashlib.sha256(data).hexdigest()


if (
    sha(archive.read_bytes())
    != "545f4a60fedf77047cd78bd1aacb9c2717d7e333cfb0efad40bc412097ec8294"
):
    raise SystemExit("unexpected PalmDB archive")
with ZipFile(archive) as z:
    z.extractall(out)
    for name in z.namelist():
        data = z.read(name)
        print(sha(data), len(data), name)
    prc = z.read("t3/palm/launcher/garux.k105.prc")
(count,) = struct.unpack_from(">H", prc, 76)
resources = [struct.unpack_from(">4sHI", prc, 78 + 10 * i) for i in range(count)]
pages = {
    n: prc[start : resources[i + 1][2]]
    for i, (kind, n, start) in enumerate(resources)
    if kind == b"page"
}
payload = b"".join(pages[i] for i in range(len(pages)))
magic, start, end = struct.unpack_from("<III", payload, 36)
assert magic == 0x016F2818 and start == 0 and end == 1000796
assert b"initrd=0xA0400000,540672" in prc
kernel = payload[:end]
image = zlib.decompress(kernel[kernel.index(b"\x1f\x8b\x08") :], 31)
config = zlib.decompress(image[image.index(b"IKCFG_ST") + 8 :], 31)
for name, data in [
    ("zImage", kernel),
    ("initrd.squashfs", payload[end : end + 540672]),
    ("Image", image),
    ("palmdb.config", config),
]:
    (out / name).write_bytes(data)
    print(sha(data), len(data), name)
banner = image.index(b"Linux version ")
print(image[banner : image.index(b"\0", banner)].decode())
