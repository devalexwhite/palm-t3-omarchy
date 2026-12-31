set -eu
source tools/env.sh
cd "$S/squash/squashfs-tools"
sed -i 's/= time(NULL);/= 1782864000;/' mksquashfs.c
make CFLAGS="-I. -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE -O2 -fcommon -include sys/sysmacros.h -std=gnu89"
cd "$ROOT"
D=$B/sd/PalMarchy
# Recreate the staging tree so renamed binaries cannot leak into the image.
rm -rf "$B/system"
mkdir -p "$D"/{config,home/Documents,system} "$B/system/bin"
cp -r rootfs/home/. "$D/home"
cp "$B/palmarchy" "$B/system/bin/"
touch -d "@$SOURCE_DATE_EPOCH" "$B/system" "$B/system/bin" "$B/system/bin/palmarchy"
"$S/squash/squashfs-tools/mksquashfs" "$B/system" "$D/system/rootfs.squashfs" -noappend -all-root -le
(cd "$D"; sha256sum boot/zImage boot/initramfs.gz system/rootfs.squashfs > boot/manifest.txt)
