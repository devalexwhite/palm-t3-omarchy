"""Exercise the ARM resource from the final PRC without a Palm OS ROM.

Stand in for Palm's PceNativeCall with identity mappings and big-endian
arguments. The real ARM code must move the initrd, construct ATAGs and start
the exact SD zImage. Only the console arguments differ from a physical launch.
"""

import struct
from pathlib import Path

b = Path("build")
prc = Path("dist/PalmT3Omarchy.prc").read_bytes()
(count,) = struct.unpack_from(">H", prc, 76)
resources = [struct.unpack_from(">4sHI", prc, 78 + 10 * i) for i in range(count)]
arm = next(
    prc[off : resources[i + 1][2]]
    for i, (t, n, off) in enumerate(resources)
    if t == b"armc" and n == 0
)
kernel = (b / "sd/PalmT3Omarchy/boot/zImage").read_bytes()
rd = (b / "sd/PalmT3Omarchy/boot/initramfs.gz").read_bytes()
cmd = b"console=tty0 console=ttyS3,115200n8 loglevel=6 rdinit=/init\0"
table = 0xA2D00000
mapping = b"".join(struct.pack("<I", (i << 20) | 0xC1A) for i in range(4096))
state = struct.pack(
    "<17I", table, table, 0x69000010, 0, 0xA0000000, 0x4000000, 0, 0, 829, *([0] * 8)
)
stack = struct.pack(
    ">8I", 7, 0xA3000000, len(rd), 0xA1000000, len(kernel), 0xA2300000, 3, 0xA2900000
)
with (b / "ram.bin").open("wb") as f:
    for addr, data in [
        (0xA1000000, rd),
        (0xA2300000, kernel),
        (0xA2800000, arm),
        (0xA2900000, state),
        (0xA2C00000, stack),
        (table, mapping),
        (0xA3000000, cmd),
    ]:
        f.seek(addr - 0xA0000000)
        f.write(data)
    f.truncate(64 << 20)
with (b / "blank.bin").open("wb") as f:
    f.truncate(16 << 20)
