"""Exercise the ARM resource from the final PRC without a Palm OS ROM.

Stand in for Palm's PceNativeCall with Palm OS 5's real Tungsten T3 virtual
memory layout (virtual 0x00000000..0x03ffffff -> physical 0xa0000000..0xa3ffffff,
TTB at 0xa0004000, virtual TTB at 0x00004000, MMU enabled in client domain mode).
The real ARM code must identity-map itself, clean/disable caches and MMU,
switch off virtual stack/frame pointers, move the initrd, construct ATAGs and
start the exact SD zImage. Only the console arguments differ from a physical launch.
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

# Real Tungsten T3 Palm OS page table: 64 MiB SDRAM at 0xA0000000 mapped to VA 0x00000000.
# Only VA 0xA2800000 (the bootstrap stub below) is pre-mapped; VA 0xA2700000 (armc 0) is
# intentionally unmapped so boot_linux()'s map() + TLB/cache handling are genuinely tested.
ttb = 0xA0004000
vttb = 0x00004000
table = [0] * 4096
for i in range(64):
    table[i] = ((0xA00 + i) << 20) | 0xC1E
table[0xA28] = 0xA2800C1E
mapping = struct.pack("<4096I", *table)

# Tiny ARMv5 stub at 0xA2800000: enable MMU with TTB=0xA0004000, client domains,
# then invoke arm_entry at virtual 0x02700000 with virtual stack/args like PceNativeCall.
stub = struct.pack(
    "<16I",
    0xE3A0020A,  # mov r0, #0xa0000000
    0xE3800901,  # orr r0, r0, #0x4000
    0xEE020F10,  # mcr p15, 0, r0, c2, c0, 0   (TTB)
    0xE3A00001,  # mov r0, #1                  (domain 0 = client)
    0xEE030F10,  # mcr p15, 0, r0, c3, c0, 0   (DACR)
    0xE3A00000,  # mov r0, #0
    0xEE080F17,  # mcr p15, 0, r0, c8, c7, 0   (invalidate TLBs)
    0xEE110F10,  # mrc p15, 0, r0, c1, c0, 0
    0xE3800001,  # orr r0, r0, #1              (enable MMU)
    0xEE010F10,  # mcr p15, 0, r0, c1, c0, 0
    0xE1A00000,  # nop
    0xE1A00000,  # nop
    0xE3A00000,  # mov r0, #0
    0xE3A0162C,  # mov r1, #0x02c00000         (virtual arm_stack)
    0xE3A0D62E,  # mov sp, #0x02e00000         (virtual sp)
    0xE3A0F627,  # mov pc, #0x02700000         (virtual arm_entry)
)

state = struct.pack(
    "<17I",
    ttb,
    vttb,
    0x69000010,
    0xA0000000,
    0xA0000000,
    0x4000000,
    0,
    0,
    829,
    *([0] * 8),
)
stack = struct.pack(
    ">8I",
    7,
    0x03000000,  # virtual cmdline
    len(rd),
    0x01000000,  # virtual initrd
    len(kernel),
    0x02300000,  # virtual kernel
    3,  # ARM_boot_linux
    0x02900000,  # virtual arm_globals
)
with (b / "ram.bin").open("wb") as f:
    for addr, data in [
        (ttb, mapping),
        (0xA1000000, rd),
        (0xA2300000, kernel),
        (0xA2700000, arm),
        (0xA2800000, stub),
        (0xA2900000, state),
        (0xA2C00000, stack),
        (0xA3000000, cmd),
    ]:
        f.seek(addr - 0xA0000000)
        f.write(data)
    f.truncate(64 << 20)
with (b / "blank.bin").open("wb") as f:
    f.truncate(16 << 20)
