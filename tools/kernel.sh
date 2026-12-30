set -eu
source tools/env.sh
cd "$S/linux"
export ARCH=arm CROSS_COMPILE=$CROSS KBUILD_BUILD_USER=palm KBUILD_BUILD_HOST=omarchy
export KBUILD_BUILD_TIMESTAMP='Wed Jul 1 00:00:00 UTC 2026'
board=arch/arm/mach-pxa
if [[ ! -e $board/palmt3.c ]]; then
    patch -p1 < "$ROOT/kernel/t3.patch"
    mv "$board/palmtt3/palmtt3.c" "$board/palmt3.c"
fi
sed -i 's@"../generic.h"@"generic.h"@;s@"palmtt3_bt.h"@"palmtt3/palmtt3_bt.h"@' "$board/palmt3.c"
python3 "$ROOT/kernel/configure.py"
cp .config arch/arm/configs/omarchy_defconfig
make HOSTCC='gcc -std=gnu89 -fcommon' omarchy_defconfig > "$B/kconfig.log" 2>&1
for cfg in MACH_T3XSCALE FB_PXA USB_G_SERIAL MMC_WBSD_PALMTT3 VFAT_FS SQUASHFS TOUCHSCREEN_TSC2101 PALMTT3_BUTTONS INPUT_EVDEV BLK_DEV_INITRD UNIX98_PTYS; do
    grep -qx "CONFIG_$cfg=y" .config || { echo "Missing $cfg"; exit 1; }
done
! grep -Eq '^CONFIG_(PM|MTD|NET)=[ym]' .config || exit 1
echo 0 > .version
make -j12 HOSTCC='gcc -std=gnu89 -fcommon' zImage > "$B/kernel.log" 2>&1
