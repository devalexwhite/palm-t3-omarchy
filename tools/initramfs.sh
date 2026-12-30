set -eu
source tools/env.sh
BOOT=$B/sd/PalmT3Omarchy/boot
mkdir -p "$BOOT"
cp "$S/linux/arch/arm/boot/zImage" "$BOOT/"
{
    for d in bin dev dev/input dev/pts home tmp proc sys sd system; do echo dir /$d 755 0 0; done
    echo "file /init $ROOT/rootfs/init 755 0 0"
    echo "file /bin/busybox $S/busybox/busybox 755 0 0"
    if [ -f "$B/omarchy" ]; then echo "file /bin/recovery-ui $B/omarchy 755 0 0"; fi
    for app in $(sed -n 's/^#define APPLET_NO_\([a-z0-9]*\) .*/\1/p' "$S/busybox/include/applet_tables.h") '['; do
        echo "slink /bin/$app busybox 777 0 0"
    done
    cat <<NODES
nod /dev/console 600 0 0 c 5 1
nod /dev/null 666 0 0 c 1 3
nod /dev/zero 666 0 0 c 1 5
nod /dev/urandom 444 0 0 c 1 9
nod /dev/tty 666 0 0 c 5 0
nod /dev/tty0 600 0 0 c 4 0
nod /dev/tty1 600 0 0 c 4 1
nod /dev/ttygs0 600 0 0 c 127 0
nod /dev/ttyS3 600 0 0 c 4 67
nod /dev/ptmx 666 0 0 c 5 2
nod /dev/fb0 600 0 0 c 29 0
nod /dev/mmcblk0 600 0 0 b 179 0
nod /dev/mmcblk0p1 600 0 0 b 179 1
nod /dev/loop0 600 0 0 b 7 0
NODES
    for i in {0..5}; do echo nod /dev/input/event$i 600 0 0 c 13 $((64+i)); done
} > "$B/cpio.list"
"$S/linux/usr/gen_init_cpio" "$B/cpio.list" > "$B/initramfs.cpio"
gzip -9nc "$B/initramfs.cpio" > "$BOOT/initramfs.gz"
