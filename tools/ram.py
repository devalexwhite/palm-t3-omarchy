"""Emulate the post-Palm OS handoff with no proprietary ROM."""
from pathlib import Path
import struct
b = Path('build')
boot = b/'sd/PalmT3Omarchy/boot'
kernel = (boot/'zImage').read_bytes()
rd = (boot/'initramfs.gz').read_bytes()
args = b'console=tty0 console=ttyS3,115200n8 loglevel=7 rdinit=/init t3emu=1\0'
def tag(kind, body):
    body += b'\0'*(-len(body)%4)
    return struct.pack('<II',2+len(body)//4,kind)+body
tags = tag(0x54410001,struct.pack('<III',1,4096,0))
tags += tag(0x54410002,struct.pack('<II',0x4000000,0xa0000000))
tags += tag(0x54410009,args)+tag(0x54420005,struct.pack('<II',0xa1500000,len(rd)))+bytes(8)
with (b/'ram.bin').open('wb') as f:
    for offset, data in [(256,tags),(32768,kernel),(0x1500000,rd)]:
        f.seek(offset)
        f.write(data)
    f.truncate(64<<20)
with (b/'blank.bin').open('wb') as f:
    f.truncate(16<<20)
