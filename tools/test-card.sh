set -eu
source tools/env.sh
# Exercise the real FAT and SquashFS path without emulating the Winbond bus.
truncate -s 0 "$B/test.img"
truncate -s 4M "$B/test.img"
mkfs.fat -F 16 -s 1 "$B/test.img"
mcopy -i "$B/test.img" -s "$B/sd/PalmT3Omarchy" ::/
cp "$B/cpio.list" "$B/test.list"
echo "file /test.img $B/test.img 600 0 0" >> "$B/test.list"
"$S/linux/usr/gen_init_cpio" "$B/test.list" > "$B/test.cpio"
gzip -1nc "$B/test.cpio" > "$B/test.gz"
