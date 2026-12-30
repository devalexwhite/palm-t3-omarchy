set -eu
source tools/env.sh
# Exercise the real FAT and SquashFS path through the emulated Winbond controller.
truncate -s 0 "$B/test.img"
truncate -s 4M "$B/test.img"
mkfs.fat -F 16 -s 1 "$B/test.img"
mcopy -i "$B/test.img" -s "$B/sd/PalmT3Omarchy" ::/
