// SPDX-License-Identifier: GPL-2.0-only
static unsigned phase;
// Fixed-point rotation. A quarter wave at 8-bit precision fits in 34 bytes.
static int wave(unsigned a) {
  static const short sine[] = {0,   25,  50,  74,  98,  121, 142, 162, 181,
                               198, 213, 226, 237, 245, 251, 255, 256};
  int i = a & 15;
  int v = sine[(a & 16) ? 16 - i : i];
  return (a & 32) ? -v : v;
}
static void beam(int x, int y, int u, int v, Pixel c) {
  int dx = abs(u - x), dy = -abs(v - y), sx = x < u ? 1 : -1,
      sy = y < v ? 1 : -1, err = dx + dy;
  for (;;) {
    rect(x, y, 2, 2, c);
    if (x == u && y == v)
      break;
    int e = 2 * err;
    if (e >= dy) {
      err += dy;
      x += sx;
    }
    if (e <= dx) {
      err += dx;
      y += sy;
    }
  }
}
static void cube(unsigned t, int cy, int radius, int intensity) {
  int x[8], y[8], z[8];
  int a = wave(t), b = wave(t + 16), c = wave(t / 2 + 5), d = wave(t / 2 + 21);
  for (int i = 0; i < 8; i++) {
    int u = i & 1 ? radius : -radius, v = i & 2 ? radius : -radius,
        w = i & 4 ? radius : -radius;
    int rx = (u * b - w * a) / 256, rz = (w * b + u * a) / 256;
    z[i] = (v * c + rz * d) / 256;
    x[i] = 160 + rx * 360 / (360 + z[i]);
    y[i] = cy + (v * d - rz * c) * 360 / 256 / (360 + z[i]);
  }
  for (int i = 0; i < 8; i++)
    for (int bit = 1; bit <= 4; bit *= 2)
      if (!(i & bit)) {
        int j = i | bit;
        Pixel color = blend(CYAN, PINK, clamp(128 + z[i] + z[j], 256));
        beam(x[i], y[i], x[j], y[j], blend(BASE, color, intensity));
      }
}
static void draw_demo(void) {
  int horizon = height * 7 / 10, depth = height - horizon;
  for (int y = 0; y < horizon; y++)
    rect(0, y, 320, 1, blend(BASE, PINK, 145 * y * y / (horizon * horizon)));
  for (unsigned i = 0; i < 145; i++) {
    int size = 1 + i % 3;
    rect((i * 139 + 320 - (phase * size) % 320) % 320,
         (i * 73 + i * i * 43) % horizon, size, 1, i % 3 ? MUTED : FG);
  }
  int r = height / 5;
  for (int j = -r; j < r; j++) {
    if (j > 0 && j % 9 < 1 + j * 5 / r)
      continue;
    int w = r;
    while (w * w + j * j > r * r)
      w--;
    rect(160 - w, horizon - r / 2 + j, 2 * w + 1, 1,
         blend(GOLD, RED, (r + j) * 128 / r));
  }
  rect(0, horizon, 320, depth, BASE);
  for (int i = -9; i <= 9; i++)
    beam(160 + i * 18, horizon, 160 + i * 103, height, EDGE);
  for (int i = 0; i < 256; i += 32) {
    int z = i + ((phase * 2) & 31);
    rect(0, horizon + depth * z * z / 65536, 320, 1, blend(EDGE, BLUE, z));
  }
  rect(0, horizon, 320, 2, RED);
  for (int i = 5; i >= 0; i--) {
    unsigned t = phase + 128 - i;
    cube(t, height * 2 / 5 + wave(t / 2) * height / 4096, height / 7,
         i ? 162 - 23 * i : 256);
  }
  text(12, 10, "T3  /  AFTERGLOW", FG);
  text(242, 10, "TAP TO EXIT", FG);
}
