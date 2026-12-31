set -eu
source tools/env.sh
sed -n '/^#define FONTDATAMAX/,/^};/p' "$S/linux/drivers/video/console/font_6x11.c" > "$B/font.h"
flags=(-std=gnu99 -Wall -Wextra -Os -Ibuild gui/desktop.c gui/term.c)
arm-musl-gcc "${flags[@]}" -static -s -o build/palmarchy
gcc "${flags[@]}" -o build/preview
