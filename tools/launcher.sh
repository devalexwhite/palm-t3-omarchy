set -eu
source tools/env.sh
mkdir -p "$B/launcher"
python3 bootloader/payload.py > "$B/launcher/payload.h"
cd "$B/launcher"
for spec in 'icon 32x32' 'small 15x9!'; do
    read -r name n <<< "$spec"
    magick -size 32x32 xc:white -fill black -draw 'roundrectangle 1,1 30,30 5,5' \
        -fill white -draw 'rectangle 5,5 13,26 rectangle 16,5 26,13 rectangle 16,16 26,26' \
        -resize "$n" -threshold 50% -type bilevel "BMP3:$name.bmp"
done
pilrc -q "$ROOT/bootloader/launcher.rcp"
patch_sum=$(sha256sum "$ROOT/bootloader/cocoboot.patch" | awk '{print $1}')
if [[ ! -f "$S/coco/.patch.sha" || "$(cat "$S/coco/.patch.sha")" != "$patch_sum" ]]; then
    rm -rf "$S/coco"
    mkdir -p "$S/coco"
    tar -xf "$B/dl/coco.tar.gz" -C "$S/coco" --strip-components=1
    (cd "$S/coco" && patch -p1 < "$ROOT/bootloader/cocoboot.patch")
    printf '%s\n' "$patch_sum" > "$S/coco/.patch.sha"
fi
make -s -C "$S/coco/arm" DEFINES="$PALM_INC -w"
m68k-palmos-gcc -B"$B/host/usr/lib/gcc-lib/m68k-palmos/2.95.3-kgpd/" -B"$B/host/usr/m68k-palmos/bin/" -B"$B/host/usr/m68k-palmos/lib/" -I"$B/host/usr/m68k-palmos/include" -O -Wall -Wno-unknown-pragmas -I. -I"$S/coco/include" $PALM_INC \
    "$ROOT/bootloader/launcher.c" "$S/coco/m68k/"{mem,cpu,mach}.c -o launcher.m68k
build-prc -o "$ROOT/dist/PalmT3Omarchy.prc" -n 'Palm T3 Omarchy' -c OmT3 launcher.m68k "$S/coco/arm/cocoboot.arm" *.bin
