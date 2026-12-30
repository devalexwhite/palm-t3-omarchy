#!/bin/bash
set -eu
source tools/env.sh
bash tools/test-card.sh
cd "$S/uarm"
if ! grep -q T3_RAM socPXA.c; then
    sed -i '/soc->ram = ramInit/i\    if (getenv("T3_RAM")) {\n        FILE *f = fopen(getenv("T3_RAM"), "rb");\n        if (!f || fread(ramBuffer, 1, deviceGetRamSize(), f) != deviceGetRamSize()) abort();\n        fclose(f);\n        cpuSetReg(soc->cpu, 0, 0); cpuSetReg(soc->cpu, 1, 829);\n        cpuSetReg(soc->cpu, 2, RAM_BASE+0x100); cpuSetReg(soc->cpu, 15, RAM_BASE+0x8000);\n    }' socPXA.c
    sed -i '/other regs, TODO/a\        case 0x02 ... 0x13: case 0x16 ... 0x19: val = 0; break; /* disconnected, no endpoint events */' pxa255_UDC.c
    sed -i 's/lcd->frameNum \& 63/lcd->frameNum \& 7/; /SDL_UpdateWindowSurface(mWindow);/a\        if (getenv("T3_BMP")) SDL_SaveBMP(mScreen,getenv("T3_BMP"));' pxa_LCD.c
fi
make OPT='-O2 -std=gnu11 -fcommon -ffunction-sections -Wl,--gc-sections' -j12 > "$B/uarm-build.log" 2>&1
cd "$ROOT"
python3 tools/ram.py
SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} T3_RAM=$B/ram.bin exec "$S/uarm/uARM" -r "$B/blank.bin"
