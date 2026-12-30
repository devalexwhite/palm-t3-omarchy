#!/bin/bash
set -eu
source tools/env.sh
bash tools/test-card.sh
cd "$S/uarm"
if ! grep -q T3_RAM socPXA.c; then
    for file in $(awk '/^--- /{print substr($2,3)}' "$ROOT/tools/uarm.patch"); do
        sed -i 's/\r$//' "$file"
    done
    patch -p1 < "$ROOT/tools/uarm.patch"
fi
make OPT='-O2 -std=gnu11 -fcommon -ffunction-sections -Wl,--gc-sections' -j12 > "$B/uarm-build.log" 2>&1
cd "$ROOT"
python3 tools/ram.py
SDL_VIDEODRIVER=${SDL_VIDEODRIVER:-dummy} T3_RAM=$B/ram.bin exec "$S/uarm/uARM" -r "$B/blank.bin" -s "$B/test.img"
