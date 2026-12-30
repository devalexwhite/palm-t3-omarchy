// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <sys/types.h>
#define COLS 53
#define ROWS 256
typedef struct {
  unsigned char ch, ink, paper;
} Cell;
typedef struct {
  Cell data[ROWS][COLS];
  int master, w, h, x, y, saved_x, saved_y, first, offset;
  int esc, count, args[10], ink, paper;
  pid_t pid;
} Terminal;
void term_open(Terminal *);
void term_size(Terminal *, int w, int h);
void term_feed(Terminal *, unsigned char);
void term_close(Terminal *);
