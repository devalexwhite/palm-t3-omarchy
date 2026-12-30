// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include "term.h"
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

void term_size(Terminal *t, int w, int h) {
  if (w == t->w && h == t->h)
    return;
  struct winsize ws = {h, w, 0, 0};
  int last = t->first + t->y;
  t->w = w;
  t->h = h;
  t->first = last >= h ? last - h + 1 : 0;
  t->y = last - t->first;
  t->offset = 0;
  if (t->x >= w)
    t->x = w - 1;
  if (t->master >= 0)
    ioctl(t->master, TIOCSWINSZ, &ws);
}

void term_open(Terminal *t) {
  memset(t, 0, sizeof *t);
  t->ink = 7;
  t->master = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
  term_size(t, 50, 18);
  if (t->master < 0 || grantpt(t->master) < 0 || unlockpt(t->master) < 0)
    goto fail;
  char *name = ptsname(t->master);
  if (!name)
    goto fail;
  fcntl(t->master, F_SETFD, FD_CLOEXEC);
  t->pid = fork();
  if (t->pid < 0)
    goto fail;
  if (!t->pid) {
    signal(SIGCHLD, SIG_DFL);
    signal(SIGPIPE, SIG_DFL);
    if (setsid() < 0)
      _exit(1);
    int slave = open(name, O_RDWR);
    if (slave < 0)
      _exit(1);
    ioctl(slave, TIOCSCTTY, 0);
    for (int i = 0; i < 3; i++)
      dup2(slave, i);
    if (slave > 2)
      close(slave);
    setenv("TERM", "linux", 1);
    setenv("PS1", "$ ", 1);
    execl("/bin/sh", "sh", "-i", (char *)NULL);
    _exit(127);
  }
  return;
fail:
  term_close(t);
  for (const char *p = "PTY unavailable"; *p; p++)
    term_feed(t, *p);
}

void term_close(Terminal *t) {
  if (t->master >= 0)
    close(t->master);
  t->master = -1;
}

static int limit(int x, int n) { return x < 0 ? 0 : x >= n ? n - 1 : x; }
static void newline(Terminal *t) {
  if (++t->y < t->h)
    return;
  t->y--;
  if (t->first + t->h == ROWS) {
    memmove(t->data, t->data + 1, sizeof(t->data) - sizeof(t->data[0]));
  } else
    t->first++;
  memset(t->data[t->first + t->y], 0, sizeof(t->data[0]));
}
static void csi(Terminal *t, int op) {
  int a = t->args[0], n = a ? a : 1;
  int x = limit(t->x, t->w), y = t->y;
  Cell *line = t->data[t->first + y];
  switch (op) {
  case 'H':
  case 'f':
    y = n - 1;
    x = t->args[1] - 1;
    break;
  case 'G':
    x = n - 1;
    break;
  case 'd':
    y = n - 1;
    break;
  case 'A':
    y -= n;
    break;
  case 'B':
    y += n;
    break;
  case 'C':
    x += n;
    break;
  case 'D':
    x -= n;
    break;
  case 's':
    t->saved_x = x;
    t->saved_y = y;
    break;
  case 'u':
    x = t->saved_x;
    y = t->saved_y;
    break;
  case 'J':
  case 'K': {
    int start = op == 'J' ? 0 : y, end = op == 'J' ? t->h - 1 : y;
    for (int i = start; i <= end; i++)
      for (int j = 0; j < t->w; j++)
        if (a == 2 || (a == 0 && (i > y || (i == y && j >= x))) ||
            (a == 1 && (i < y || (i == y && j <= x))))
          t->data[t->first + i][j] = (Cell){0};
    break;
  }
  case 'P':
    if (n > t->w - x)
      n = t->w - x;
    memmove(line + x, line + x + n, (t->w - x - n) * sizeof(Cell));
    memset(line + t->w - n, 0, n * sizeof(Cell));
    break;
  case 'm':
    for (int i = 0; i <= t->count; i++) {
      int c = t->args[i];
      if (c == 0 || c == 39)
        t->ink = 7;
      if (c == 0 || c == 49)
        t->paper = 0;
      if (c >= 30 && c <= 37)
        t->ink = c - 30;
      if (c >= 90 && c <= 97)
        t->ink = c - 90;
      if (c >= 40 && c <= 47)
        t->paper = c - 40;
      if (c == 7) {
        int tmp = t->paper;
        t->paper = t->ink;
        t->ink = tmp;
      }
    }
    break;
  }
  t->x = limit(x, t->w);
  t->y = limit(y, t->h);
}
void term_feed(Terminal *t, unsigned char ch) {
  if (t->esc == 3) {
    if (ch == 7)
      t->esc = 0;
    else if (ch == 27)
      t->esc = 1;
    return;
  }
  if (t->esc == 1) {
    t->esc = ch == '[' ? 2 : ch == ']' ? 3 : 0;
    t->count = 0;
    memset(t->args, 0, sizeof t->args);
    return;
  }
  if (t->esc == 2) {
    int *arg = &t->args[t->count];
    if (ch >= '0' && ch <= '9') {
      if (*arg < 1000)
        *arg = *arg * 10 + ch - '0';
    } else if (ch == ';' && t->count < 9)
      t->count++;
    else if (ch >= 64) {
      csi(t, ch);
      t->esc = 0;
    }
    return;
  }
  if (ch == 27)
    t->esc = 1;
  else if (ch == '\r')
    t->x = 0;
  else if (ch == '\n')
    newline(t);
  else if (ch == '\b' && t->x)
    t->x--;
  else if (ch == '\t')
    t->x = limit((t->x + 8) & ~7, t->w);
  else if (ch >= 32) {
    if (t->x >= t->w) {
      t->x = 0;
      newline(t);
    }
    t->data[t->first + t->y][t->x++] = (Cell){ch, t->ink, t->paper};
  }
}
