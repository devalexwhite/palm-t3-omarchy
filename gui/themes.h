// SPDX-License-Identifier: GPL-2.0-only
// Keep the first eight entries in ANSI order so existing PTY cells recolor.
typedef struct {
  const char *name;
  Pixel colors[12];
} Theme;
static const Theme themes[] = {
    {"Tokyo Night",
     {RGB(0x171924), RGB(0xf7768e), RGB(0x9ece6a), RGB(0xffc178), RGB(0x7aa2f7),
      RGB(0xbb9af7), RGB(0x7dcfff), RGB(0xc0caf5), RGB(0x10111b), RGB(0x414868),
      RGB(0x909dc8), RGB(0x292e42)}},
    {"Gruvbox",
     {RGB(0x282828), RGB(0xfb4934), RGB(0xb8bb26), RGB(0xfabd2f), RGB(0xfe8019),
      RGB(0xd3869b), RGB(0x8ec07c), RGB(0xebdbb2), RGB(0x1d2021), RGB(0x665c54),
      RGB(0xbdae93), RGB(0x3c3836)}},
    {"Catppuccin",
     {RGB(0x1e1e2e), RGB(0xf38ba8), RGB(0xa6e3a1), RGB(0xf9e2af), RGB(0xcba6f7),
      RGB(0xf5c2e7), RGB(0x94e2d5), RGB(0xcdd6f4), RGB(0x11111b), RGB(0x585b70),
      RGB(0xa6adc8), RGB(0x313244)}},
    {"Everforest",
     {RGB(0x2d353b), RGB(0xe67e80), RGB(0xa7c080), RGB(0xdbbc7f), RGB(0x83c092),
      RGB(0xd699b6), RGB(0x7fbbb3), RGB(0xd3c6aa), RGB(0x1e2529), RGB(0x56635f),
      RGB(0x9da9a0), RGB(0x374145)}},
    {"Nord",
     {RGB(0x2e3440), RGB(0xbf616a), RGB(0xa3be8c), RGB(0xebcb8b), RGB(0x88c0d0),
      RGB(0xb48ead), RGB(0x81a1c1), RGB(0xeceff4), RGB(0x202530), RGB(0x4c566a),
      RGB(0xb6c2d6), RGB(0x3b4252)}}};
static int theme;
#define ansi (themes[theme].colors)
#define BG ansi[0]
#define RED ansi[1]
#define GREEN ansi[2]
#define GOLD ansi[3]
#define BLUE ansi[4]
#define PINK ansi[5]
#define CYAN ansi[6]
#define FG ansi[7]
#define BASE ansi[8]
#define EDGE ansi[9]
#define MUTED ansi[10]
#define SEL ansi[11]

static Pixel blend(Pixel a, Pixel b, int t) {
  t >>= 3; // Five fractional bits keep packed red and blue independent.
  int u = 32 - t;
  return ((((a & 0xf81f) * u + (b & 0xf81f) * t) >> 5) & 0xf81f) |
         ((((a & 0x07e0) * u + (b & 0x07e0) * t) >> 5) & 0x07e0);
}
