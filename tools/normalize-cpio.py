"""Give all generated newc entries a common time, including directories."""

import os
from pathlib import Path

path = Path("build/initramfs.cpio")
data = bytearray(path.read_bytes())
pos = 0
while data[pos : pos + 6] == b"070701":
    size = int(data[pos + 54 : pos + 62], 16)
    length = int(data[pos + 94 : pos + 102], 16)
    data[pos + 46 : pos + 54] = ("%08x" % int(os.environ["SOURCE_DATE_EPOCH"])).encode()
    pos = (pos + 110 + length + 3) & ~3
    pos = (pos + size + 3) & ~3
assert pos and not any(data[pos:])
path.write_bytes(data)
