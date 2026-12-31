set -eu
source tools/env.sh
patch_sum=$(sha256sum "$ROOT/kernel/t3.patch" | awk '{print $1}')
if [[ ! -f "$S/linux/.patch.sha" || "$(cat "$S/linux/.patch.sha")" != "$patch_sum" ]]; then
    rm -rf "$S/linux"
    mkdir -p "$S/linux"
    tar -xf "$B/dl/linux.tar.gz" -C "$S/linux" --strip-components=1
    (cd "$S/linux" && patch -p1 < "$ROOT/kernel/t3.patch")
    printf '%s\n' "$patch_sum" > "$S/linux/.patch.sha"
fi
cd "$S/linux"
export KCONFIG_NOTIMESTAMP=1 ARCH=arm CROSS_COMPILE=$CROSS KBUILD_BUILD_USER=palm KBUILD_BUILD_HOST=palmarchy
export KBUILD_BUILD_TIMESTAMP='Wed Jul 1 00:00:00 UTC 2026'
board=arch/arm/mach-pxa
cp "$ROOT/kernel/arch/arm/mach-pxa/palmt3.c" "$board/palmt3.c"
python3 "$ROOT/kernel/configure.py"
cp .config arch/arm/configs/palmarchy_defconfig
make HOSTCC='gcc -std=gnu89 -fcommon' palmarchy_defconfig > "$B/kconfig.log" 2>&1
for cfg in MACH_T3XSCALE FB_PXA USB_G_SERIAL MMC_WBSD_PALMTT3 VFAT_FS SQUASHFS TOUCHSCREEN_TSC2101 PALMTT3_BUTTONS INPUT_EVDEV BLK_DEV_INITRD UNIX98_PTYS; do
    grep -qx "CONFIG_$cfg=y" .config || { echo "Missing $cfg"; exit 1; }
done
! grep -Eq '^CONFIG_(PM|MTD|NET)=[ym]' .config || exit 1
echo 0 > .version
make -j12 HOSTCC='gcc -std=gnu89 -fcommon' zImage > "$B/kernel.log" 2>&1
