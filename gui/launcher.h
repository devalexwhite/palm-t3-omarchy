// SPDX-License-Identifier: GPL-2.0-only
enum { GRID, PALETTES, TOOLS };
static int page, demo;
static long next_frame;
static const int commands[] = {0, 6, 7, 8, 9, 10, 11, 12};
static const char *labels[] = {"Terminal", "Files", "Notes",
                               "Themes",   "Demo",  "Tools",
                               "Keyboard", "Split", "Full screen"};

static void launcher(int index) {
  page = GRID;
  menu = index;
}
static int rows(void) {
  return page == GRID ? 3 : page == TOOLS ? COUNT(commands) : COUNT(themes);
}
static int grid_top(void) { return height == 320 ? 78 : 133; }
static int row_height(void) { return (height - grid_top() - 29) / rows(); }

static void activate(int i) {
  if (page == PALETTES) {
    theme = i;
    FILE *f = fopen(".theme", "w");
    if (!f)
      toast("Theme active for this session only");
    else {
      int ok = fprintf(f, "%d\n", theme);
      if (fclose(f) || ok < 0)
        toast("Theme active for this session only");
    }
    launcher(3);
  } else if (page == TOOLS)
    choose(commands[i]);
  else
    switch (i) {
    case 0:
      focus_tile(TERM);
      menu = -1;
      break;
    case 1:
    case 2:
      choose(i);
      break;
    case 3:
      page = PALETTES;
      menu = theme;
      break;
    case 4:
      menu = -1;
      demo = 1;
      phase = 0;
      next_frame = millis();
      break;
    case 5:
      page = TOOLS;
      menu = 0;
      break;
    case 6:
      choose(3);
      break;
    case 7:
      choose(5);
      break;
    case 8:
      choose(4);
      break;
    }
}

static void launcher_tap(int x, int y) {
  int dy = y - grid_top();
  if (dy < 0 || dy >= rows() * row_height() || x < 10 || x >= 310)
    launcher(page == GRID ? -1 : page == TOOLS ? 5 : 3);
  else {
    int row = dy / row_height();
    activate(page == GRID ? 3 * row + (x - 10) / 100 : row);
  }
}

// Each row is a twelve-bit mask, scaled to either slider position.
static const unsigned short icons[][12] = {
    {0, 0xfff, 0x801, 0xfff, 0x801, 0xa01, 0x901, 0xa79, 0x801, 0xfff},
    {0, 0x780, 0x840, 0x83e, 0xfff, 0x801, 0x801, 0x801, 0x801, 0xfff},
    {0x7fc, 0x404, 0x5c4, 0x404, 0x5f4, 0x404, 0x5f4, 0x404, 0x41c, 0x428,
     0x7f0},
    {0x078, 0x186, 0x221, 0x481, 0x403, 0x90e, 0x810, 0x890, 0x408, 0x408,
     0x3f0},
    {0x060, 0x198, 0x606, 0x801, 0xc03, 0xb0d, 0x861, 0x861, 0x861, 0x462,
     0x264, 0x1f8},
    {0x018, 0x028, 0x04b, 0x041, 0x083, 0x13e, 0x240, 0x480, 0x900, 0x900,
     0x600},
    {0, 0, 0xfff, 0x801, 0xa95, 0x801, 0xa95, 0x801, 0x9f9, 0xfff},
    {0, 0xfff, 0x841, 0x841, 0x841, 0x87f, 0x841, 0x841, 0x841, 0xfff},
    {0, 0xf0f, 0x801, 0x801, 0, 0, 0, 0x801, 0x801, 0xf0f}};

static void banner(int h) {
  for (int y = 0; y < h; y++)
    rect(0, y, 320, 1,
         y < h / 2 ? blend(BASE, PINK, 230 * y / h)
                   : blend(blend(BASE, PINK, 115), RED, (y - h / 2) * 480 / h));
  for (int i = 0; i < 55; i++)
    rect(i * 137 % 320, (i * i * 13 + 7) % (h * 2 / 3), 1, 1, FG);
  int r = h / 4;
  for (int j = -r; j <= r; j++) {
    int w = r;
    while (w * w + j * j > r * r)
      w--;
    rect(241 - w, h * 3 / 5 + j, 2 * w + 1, 1,
         blend(GOLD, FG, (r - j) * 80 / r));
  }
  for (int x = 0; x < 320; x++) {
    int d = abs(x - 165), e = abs(x - 302);
    int y = h * 4 / 5 - min(h / 3, max(0, h / 3 - min(d, e) * 2 / 5)) +
            abs(x % 17 - 8) / 3;
    rect(x, y, 1, h - y, blend(EDGE, PINK, 55));
    y = h * 3 / 4 + min(x, 320 - x) / 8 - abs(x % 61 - 30) / 4;
    rect(x, y, 1, h - y, SEL);
    y = h - 5 - abs(x - 200) / 16 - abs(x % 53 - 26) / 6;
    rect(x, y, 1, h - y, BASE);
  }
  for (int x = 0; x < 320; x += 7) {
    int y = h - 5 - abs(x - 200) / 16 - abs(x % 53 - 26) / 6;
    int size = 4 + (x * 43 % 13);
    for (int j = 0; j < size; j++)
      rect(x - j / 4, y - size + j, 1 + 2 * (j / 4), 1, BASE);
  }
  const char *title = page == GRID    ? "PalMarchy"
                      : page == TOOLS ? "TOOLS"
                                      : "THEMES";
  int y = h / 3 - 12;
  for (int i = 0; title[i]; i++)
    for (int j = 0; j < 11; j++)
      for (int k = 0; k < 6; k++)
        if (fontdata_6x11[title[i] * 11 + j] & (128 >> k)) {
          rect(16 + i * 18 + k * 3, y + j * 3 + 2, 3, 3, BASE);
          rect(16 + i * 18 + k * 3, y + j * 3, 3, 3, RGB(0xfff4df));
        }
}
static void draw_launcher(void) {
  int top = grid_top(), rh = row_height();
  rect(0, 0, 320, height, BASE);
  banner(top - 2);
  for (int i = 0; i < (page == GRID ? 9 : rows()); i++) {
    int x = 12 + (page == GRID ? i % 3 * 100 : 0),
        y = top + (page == GRID ? i / 3 : i) * rh + 2;
    int w = page == GRID ? 96 : 296, h = rh - 4;
    int active = i == menu;
    rect(x, y, w, h, active ? BLUE : BG);
    if (active)
      rect(x + 2, y + 2, w - 4, h - 4, blend(BG, BLUE, 50));
    if (page == GRID) {
      const int ink[] = {6, 3, 2, 5, 1, 4, 4, 6, 5};
      int s = height == 320 ? 2 : 3;
      for (int j = 0; j < 12; j++)
        for (int k = 0; k < 12; k++)
          if (icons[i][j] & (2048 >> k))
            rect(x + 48 + (k - 6) * s, y + (h - 15) / 2 + (j - 6) * s, s, s,
                 ansi[ink[i]]);
      const char *name = i == 6 && keyboard ? "Hide keys"
                         : i == 8 && full   ? "Restore"
                                            : labels[i];
      text(x + 48 - 3 * strlen(name), y + h - 17, name, active ? CYAN : FG);
    } else {
      int cy = y + (h - 11) / 2;
      if (page == TOOLS)
        text(x + 14, cy, items[commands[i]], i == 7 ? RED : FG);
      else {
        text(x + 12, cy, i == theme ? "*" : " ", CYAN);
        text(x + 26, cy, themes[i].name, FG);
        for (int j = 0; j < 7; j++)
          rect(x + 148 + j * 19, cy - 2, 16, 15, themes[i].colors[j + 1]);
      }
    }
  }
  char batt[24] = "Tungsten T3";
  if (millivolts >= 2500 && millivolts <= 4500)
    snprintf(batt, sizeof batt, "BAT %d mV", millivolts);
  text(14, height - 20, page == GRID ? themes[theme].name : "< Back", CYAN);
  text(306 - strlen(batt) * 6, height - 20, batt, MUTED);
}
