from pathlib import Path
import zlib

base = Path("build/sd/PalmT3Omarchy")
print("typedef struct { char *name; UInt32 size, crc; } Payload;")
print("static const Payload files[] = {")
for path in (
    "boot/zImage",
    "boot/initramfs.gz",
    "system/rootfs.squashfs",
    "boot/manifest.txt",
):
    data = (base / path).read_bytes()
    if not 0 < len(data) < 8 * 1024 * 1024:
        raise SystemExit("Invalid T3 payload size: " + path)
    print(' {"/PalmT3Omarchy/%s",%dUL,0x%08xUL},' % (path, len(data), zlib.crc32(data)))
print("};\nstatic const UInt32 crc_table[] = {")
for value in range(256):
    for i in range(8):
        value = (value >> 1) ^ (0xEDB88320 if value & 1 else 0)
    print("0x%08xUL," % value)
print("};")
