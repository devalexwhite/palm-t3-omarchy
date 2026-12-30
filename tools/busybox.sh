set -eu
source tools/env.sh
M=$B/host/musl
mkdir -p "$B/host/bin"
sh "$S/musl/tools/musl-gcc.specs.sh" "$M/include" "$M/lib" /lib/ld-musl-arm.so.1 > "$M/specs"
cat > "$B/host/bin/arm-musl-gcc" <<END
#!/bin/sh
exec arm-linux-gnueabi-gcc -specs=$M/specs -march=armv5te -mfloat-abi=soft -idirafter $B/host/usr/include/arm-linux-gnueabi -idirafter $B/host/usr/include "\$@"
END
chmod +x "$B/host/bin/arm-musl-gcc"
cd "$S/busybox"
export ARCH=arm CROSS_COMPILE=$CROSS
for opt in $(cat "$ROOT/rootfs/applets"); do echo CONFIG_${opt%=*}=${opt#*=}; done | sed -E 's/=(.*[A-Z_].*)$/=y/' > mini
make allnoconfig
sed -E "s/^# (CONFIG_[[:alnum:]_]+) is not set$/\1=n/" .config > base
awk -F= 'NR==FNR {opt[$1]=$2; next} ($1 in opt) {print $1 "=" opt[$1]; delete opt[$1]; next} {print} END {for (key in opt) print key "=" opt[key]}' mini base > .config
yes "" | make oldconfig
make -j12 CC=arm-musl-gcc
