// SPDX-License-Identifier: GPL-2.0-only
// Original launch illustration for the terminal greeting. No bitmap assets.
static void liftoff(int x, int y) {
  static const Pixel sky[] = {RGB(0x25294c), RGB(0x353468), RGB(0x504081),
                              RGB(0x754e92), RGB(0xab6592), RGB(0xe68787),
                              RGB(0xffba87), RGB(0xffda98)};
  for (int j = 0; j < 64; j++)
    rect(x, y + j, 90, 1, sky[j / 8]);
  for (int i = 0; i < 25; i++)
    rect(x + (i * 47 + 7) % 88, y + (i * i * 7 + 5) % 31, 1, 1, FG);
  rect(x + 16, y + 12, 5, 1, FG);
  rect(x + 18, y + 10, 1, 5, FG);
  // Low sun, then two ridgelines.
  for (int dy = -10; dy <= 10; dy++)
    for (int dx = -10; dx <= 10; dx++)
      if (dx * dx + dy * dy < 106)
        rect(x + 68 + dx, y + 41 + dy, 1, 1, RGB(0xffe4ad));
  for (int i = 0; i < 90; i++) {
    int far = min(49, min(33 + abs(i - 21) * 2 / 3, 38 + abs(i - 83) * 2 / 3));
    int near = min(60, min(43 + abs(i - 3) / 2, 49 + abs(i - 89) / 3));
    rect(x + i, y + far, 1, 64 - far, RGB(0x514178));
    rect(x + i, y + near, 1, 64 - near, RGB(0x2e2d55));
  }
  for (int j = 0; j < 30; j++) {
    int w = 1 + j * j / 55;
    rect(x + 42 - w, y + 34 + j, 2 * w + 1, 1, RGB(0xfdb599));
    rect(x + 42 - w / 2, y + 34 + j, w + 1, 1, RGB(0xffedbd));
  }
  for (int i = 0; i < 5; i++) {
    rect(x + 35 + i, y + 34 - i * 2, 1, i + 2, RED);
    rect(x + 49 - i, y + 34 - i * 2, 1, i + 2, RED);
  }
  for (int j = 0; j < 23; j++) {
    int w = min(4, j / 2);
    rect(x + 42 - w, y + 10 + j, 2 * w + 1, 1, j < 7 ? RED : RGB(0xe6edf9));
    if (j >= 7)
      rect(x + 45, y + 10 + j, 2, 1, RGB(0x94a3db));
  }
  rect(x + 40, y + 20, 5, 5, EDGE);
  rect(x + 41, y + 21, 3, 3, CYAN);
  rect(x + 38, y + 33, 9, 2, BASE);
  rect(x + 40, y + 35, 5, 5, GOLD);
  for (int i = 0; i < 7; i++) {
    int cx = 43 + ((i % 2) ? -1 : 1) * i * 4, cy = 58 + (i * 3) % 6;
    for (int j = -6; j < 5; j++) {
      int w = 8 - j * j / 6;
      rect(x + cx - w, y + cy + j, 2 * w, 1,
           i < 3 ? RGB(0xffe1c1) : RGB(0xe6a5af));
    }
  }
}
