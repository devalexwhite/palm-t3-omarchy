set -eu
source tools/env.sh
cd "$S/musl"
./configure --target=arm-linux-gnueabi --prefix="$B/host/musl" --disable-shared CC=arm-linux-gnueabi-gcc CFLAGS="-march=armv5te -mfloat-abi=soft -Os" > "$B/musl.log" 2>&1
make -j12 install >> "$B/musl.log" 2>&1
