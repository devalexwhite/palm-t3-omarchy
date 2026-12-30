// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include "font.h"
#include "term.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <linux/kd.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <unistd.h>

typedef struct {
  int x, y, w, h;
} Rect;
typedef uint16_t Pixel;
enum { TERM, FILES, NOTES, EXTRA, N };
static int order[N] = {TERM, FILES, NOTES, EXTRA}, panes = 3, focus, full,
           vertical;
static int height = 480, keyboard, shift, ctrl, menu = -1, super, chord,
           dirty = 1;
static Rect tile[N], clip;
static Terminal tty[N];
static Pixel frame[480][320], old[480][320], *fb;
static int pitch, redraw = 1;
#define RGB(v)                                                                 \
  ((((v) >> 8) & 0xf800) | (((v) >> 5) & 0x7e0) | (((v) >> 3) & 31))
enum {
  BG = RGB(0x171924),
  BASE = RGB(0x10111b),
  EDGE = RGB(0x414868),
  FG = RGB(0xc0caf5),
  BLUE = RGB(0x7aa2f7),
  GREEN = RGB(0x9ece6a),
  PINK = RGB(0xbb9af7),
  GOLD = RGB(0xe0af68),
  RED = RGB(0xf7768e),
  CYAN = RGB(0x7dcfff),
  MUTED = RGB(0x808db8),
  SEL = RGB(0x292e42)
};
static const Pixel ansi[] = {BG, RED, GREEN, GOLD, BLUE, PINK, CYAN, FG};
static const char *items[] = {"New terminal",  "Files",       "Notes",
                              "Show keyboard", "Full screen", "Rotate split",
                              "Close tile",    "Copy file",   "Rename file",
                              "Delete file",   "Brightness",  "Calibrate pen",
                              "Restart Palm"};
#define COUNT(a) (int)(sizeof(a) / sizeof((a)[0]))
static int min(int a, int b) { return a < b ? a : b; }
static int max(int a, int b) { return a > b ? a : b; }
static int clamp(int a, int b) { return max(0, min(a, b)); }
static long millis(void) {
  struct timeval t;
  gettimeofday(&t, NULL);
  return (t.tv_sec % 100000) * 1000 + t.tv_usec / 1000;
}
static char msg[52];
static long until, save_at;
static void toast(const char *s) {
  snprintf(msg, sizeof msg, "%s", s);
  until = millis() + 2000;
  dirty = 1;
}
static void rect(int x, int y, int w, int h, Pixel c) {
  int end = min(clip.x + clip.w, x + w), bottom = min(clip.y + clip.h, y + h);
  for (int j = max(y, clip.y); j < bottom; j++)
    for (int i = max(x, clip.x); i < end; i++)
      frame[j][i] = c;
}
static void text(int x, int y, const char *s, Pixel c) {
  for (; *s && x < clip.x + clip.w; s++, x += 6) {
    const unsigned char *g = fontdata_6x11 + (unsigned char)*s * 11;
    for (int i = 0; i < 11; i++)
      for (int j = 0; j < 6; j++)
        if (g[i] & (128 >> j))
          rect(x + j, y + i, 1, 1, c);
  }
}
#include "liftoff.h"
static int read_int(const char *path, int fallback) {
  FILE *f = fopen(path, "r");
  int v;
  if (!f)
    return fallback;
  int ok = fscanf(f, "%d", &v);
  fclose(f);
  return ok == 1 ? v : fallback;
}
static int brightness = 80;
static int cal[4] = {3728, 300, 3793, 153}, cal_step, ax, ay;
static const char *calpath = ".pen";
static int millivolts;
static void power(int value) {
  if (!fb)
    return;
  FILE *f = fopen("/sys/class/backlight/corgi-bl/brightness", "w");
  if (!f) {
    toast("Backlight unavailable");
    return;
  }
  fprintf(f, "%d\n", value);
  fclose(f);
}
static void layout(void) {
  int h = height - (keyboard ? 108 : 0);
  Rect r = {5, 5, 310, h - 10};
  memset(tile, 0, sizeof tile);
  for (int i = 0; i < panes; i++) {
    int id = order[i];
    if (full && id != focus)
      continue;
    Rect a = r;
    if (!full && i < panes - 1) {
      int alongY = r.h > r.w;
      if (!i)
        alongY = !vertical;
      if (alongY) {
        a.h = (r.h - 4) / 2;
        r.y += a.h + 4;
        r.h -= a.h + 4;
      } else {
        a.w = (r.w - 4) / 2;
        r.x += a.w + 4;
        r.w -= a.w + 4;
      }
    }
    tile[id] = a;
    if (id == TERM || id == EXTRA)
      term_size(tty + id, max(1, (a.w - 14) / 6), max(1, (a.h - 14) / 11));
  }
}
static void focus_tile(int id) {
  int i = 0;
  while (i < panes && order[i] != id)
    i++;
  if (i == panes)
    order[panes++] = id;
  focus = id;
  if ((id == TERM || id == EXTRA) && tty[id].master < 0)
    term_open(tty + id);
}
static void neighbor(int key) {
  if (full)
    full = 0;
  layout();
  Rect a = tile[focus];
  int best = 1000000, next = focus;
  for (int i = 0; i < N; i++) {
    Rect b = tile[i];
    if (!b.w)
      continue;
    int dx = (b.x - a.x) * 2 + b.w - a.w, dy = (b.y - a.y) * 2 + b.h - a.h;
    if ((key == KEY_UP && dy >= 0) || (key == KEY_DOWN && dy <= 0) ||
        (key == KEY_LEFT && dx >= 0) || (key == KEY_RIGHT && dx <= 0))
      continue;
    int d = dx * dx + dy * dy;
    if (d < best) {
      best = d;
      next = i;
    }
  }
  focus = next;
}

typedef struct {
  char name[256];
  int dir;
} Entry;
static Entry list[256];
static char cwd[768], preview[4097], note[8193], path[1100], edit[100];
static int count, current, first, reading, scroll, cursor, modified, action;
static int notes_locked;
static struct utsname info;
static int compare(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  return x->dir != y->dir ? y->dir - x->dir : strcasecmp(x->name, y->name);
}
static void refresh(void) {
  DIR *d = opendir(cwd);
  struct dirent *de;
  count = 0;
  if (!d) {
    toast("Cannot read directory");
    return;
  }
  while (count < COUNT(list) && (de = readdir(d))) {
    if (!strcmp(de->d_name, ".") ||
        (!strcmp(de->d_name, "..") && !strcmp(cwd, "/")))
      continue;
    Entry *e = &list[count++];
    snprintf(e->name, sizeof e->name, "%s", de->d_name);
    struct stat st;
    char f[1100];
    snprintf(f, sizeof f, "%s/%s", cwd, e->name);
    e->dir = !stat(f, &st) && S_ISDIR(st.st_mode);
  }
  closedir(d);
  qsort(list, count, sizeof *list, compare);
  current = clamp(current, count - 1);
}
static void select_file(void) {
  if (!count)
    return;
  snprintf(path, sizeof path, "%s/%s", cwd, list[current].name);
  if (list[current].dir) {
    char *next = realpath(path, NULL);
    if (!next || strlen(next) >= sizeof cwd || access(next, R_OK | X_OK))
      toast("Directory unavailable");
    else {
      strcpy(cwd, next);
      current = first = 0;
      refresh();
    }
    free(next);
  } else {
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode)) {
      toast("Not a regular file");
      return;
    }
    FILE *f = fopen(path, "r");
    if (!f) {
      toast("Cannot open file");
      return;
    }
    size_t n = fread(preview, 1, sizeof preview - 1, f);
    fclose(f);
    for (size_t i = 0; i < n; i++)
      if ((unsigned char)preview[i] < 32 && preview[i] != '\n')
        preview[i] = ' ';
    preview[n] = 0;
    reading = 1;
    scroll = 0;
  }
}
static int save_note(void) {
  if (!modified)
    return 1;
  FILE *f = fopen("Notes/.writing", "w");
  int ok = f && fputs(note, f) >= 0 && !fflush(f) && !fsync(fileno(f));
  if (f && fclose(f))
    ok = 0;
  if (ok && !rename("Notes/.writing", "Notes/desk.txt")) {
    modified = 0;
    return 1;
  }
  toast("Save failed. Check SD card");
  save_at = millis() + 5000;
  return 0;
}
static void file_action(void) {
  char to[1100], buf[4096];
  if (action == 10) {
    if (unlink(path))
      toast("Delete failed");
    else
      toast("File deleted");
  } else {
    if (!edit[0] || strchr(edit, '/') || !strcmp(edit, ".") ||
        !strcmp(edit, "..")) {
      toast("Invalid filename");
      return;
    }
    snprintf(to, sizeof to, "%s/%s", cwd, edit);
    struct stat st;
    if (!lstat(to, &st)) {
      toast("Name already in use");
      return;
    }
    if (action == 9) {
      if (rename(path, to))
        toast("Rename failed");
      else
        toast("Renamed");
    } else {
      int src = open(path, O_RDONLY | O_NONBLOCK);
      int dst = src >= 0 ? open(to, O_WRONLY | O_CREAT | O_EXCL, 0644) : -1;
      ssize_t n = 0;
      if (dst >= 0) {
        while ((n = read(src, buf, sizeof buf)) > 0)
          if (write(dst, buf, n) != n) {
            n = -1;
            break;
          }
        if (close(dst) || n) {
          unlink(to);
          toast("Copy failed");
        } else
          toast("Copied");
      } else
        toast("Cannot copy");
      if (src >= 0)
        close(src);
    }
  }
  action = keyboard = reading = 0;
  refresh();
}
static void type(int ch) {
  if (action) {
    int n = strlen(edit);
    if (ch == 27) {
      action = keyboard = 0;
      return;
    }
    if (ch == '\r') {
      if (action == 13) {
        if (!save_note())
          return;
        sync();
        if (fb)
          execl("/bin/reboot", "reboot", "-f", (char *)NULL);
        toast("Restart unavailable");
        action = 0;
      } else
        file_action();
    } else if (ch == 127 && n)
      edit[n - 1] = 0;
    else if (ch >= 32 && ch < 127 && n < 98) {
      edit[n] = ch;
      edit[n + 1] = 0;
    }
  } else if (focus == NOTES) {
    if (notes_locked) {
      toast("Note exceeds 8 KiB. Edit in terminal");
      return;
    }
    int n = strlen(note);
    if (ch == 127 && cursor) {
      memmove(note + cursor - 1, note + cursor, n - cursor + 1);
      cursor--;
    } else if ((ch == '\r' || (ch >= 32 && ch < 127)) && n < 8192) {
      memmove(note + cursor + 1, note + cursor, n - cursor + 1);
      note[cursor++] = ch == '\r' ? '\n' : ch;
    } else
      return;
    modified = 1;
    save_at = millis() + 700;
  } else if (focus == FILES) {
    if (ch == '\r') {
      if (reading)
        reading = 0;
      else
        select_file();
    }
    if (ch == 27 || ch == 127)
      reading = 0;
  } else {
    Terminal *t = &tty[focus];
    t->offset = 0;
    unsigned char c = ch;
    if (t->master >= 0)
      write(t->master, &c, 1);
    else
      focus_tile(focus);
  }
}
static void choose(int item) {
  menu = -1;
  switch (item) {
  case 0:
    focus_tile(tty[TERM].master < 0 ? TERM : EXTRA);
    break;
  case 1:
    focus_tile(FILES);
    refresh();
    break;
  case 2:
    focus_tile(NOTES);
    break;
  case 3:
    keyboard = !keyboard;
    break;
  case 4:
    full = !full;
    break;
  case 5:
    vertical = !vertical;
    full = 0;
    break;
  case 6:
    if (panes < 2) {
      toast("Keep one tile open");
      break;
    }
    if (!save_note())
      break;
    if (focus == TERM || focus == EXTRA)
      term_close(&tty[focus]);
    for (int i = 0; i < panes; i++)
      if (order[i] == focus) {
        memmove(order + i, order + i + 1, (panes - i - 1) * sizeof(int));
        break;
      }
    panes--;
    focus = order[0];
    full = 0;
    break;
  case 7:
  case 8:
  case 9: {
    if (focus != FILES || !count || list[current].dir) {
      toast("Select a file first");
      break;
    }
    snprintf(path, sizeof path, "%s/%s", cwd, list[current].name);
    struct stat st;
    if (lstat(path, &st) || !S_ISREG(st.st_mode)) {
      toast("Regular files only");
      break;
    }
    action = item + 1;
    keyboard = item != 9;
    edit[0] = 0;
    break;
  }
  case 10:
    brightness = brightness >= 210 ? 40 : brightness + 45;
    power(brightness);
    break;
  case 11:
    cal_step = 1;
    keyboard = 0;
    break;
  case 12:
    action = 13;
    keyboard = 0;
    break;
  }
  layout();
}
static void key(int code, int value) {
  static long center_down;
  static int pending_center;
  dirty = 1;
  if (code == KEY_F3 || code == KEY_F4) {
    if (value) {
      height = code == KEY_F3 ? 320 : 480;
      redraw = 1;
      layout();
    }
    return;
  }
  if (code == KEY_F7) {
    if (value == 1) {
      super = 1;
      chord = 0;
    } else if (!value) {
      if (super && !chord) {
        if (action || cal_step)
          action = cal_step = keyboard = 0;
        else
          menu = menu < 0 ? 0 : -1;
      }
      super = 0;
    }
    return;
  }
  // Never let a held selection confirm the dialog it just opened.
  if (code == KEY_ENTER) {
    if (value == 2)
      return;
    if (!value && pending_center) {
      pending_center = 0;
      if (millis() - center_down >= 500)
        menu = 0;
      else
        type('\r');
      return;
    }
    if (value && !super && menu < 0 && !action && !cal_step) {
      pending_center = 1;
      center_down = millis();
      return;
    }
  }
  if (!value)
    return;
  if (action || cal_step) {
    if (code == KEY_ENTER && action)
      type('\r');
    if (code == KEY_LEFT)
      action = cal_step = keyboard = 0;
    return;
  }
  int dir = code == KEY_UP || code == KEY_LEFT || code == KEY_DOWN ||
            code == KEY_RIGHT;
  int step = code == KEY_UP || code == KEY_LEFT ? -1 : 1;
  if (super) {
    chord = 1;
    menu = -1;
    if (value == 2)
      return;
    if (dir)
      neighbor(code);
    if (code == KEY_ENTER)
      choose(0);
    if (code == KEY_F9)
      choose(1);
    if (code == KEY_F10)
      choose(2);
    if (code == KEY_F11)
      choose(5);
    if (code == KEY_F12)
      choose(4);
  } else if (menu >= 0) {
    if (dir)
      menu = (menu + step + COUNT(items)) % COUNT(items);
    if (code == KEY_ENTER)
      choose(menu);
  } else if (code >= KEY_F9 && code <= KEY_F12) {
    // Calendar and Contacts share a matrix column with Voice.
    const int shortcuts[] = {1, 2, 5, 4};
    if (value == 1)
      choose(shortcuts[code - KEY_F9]);
  } else if (dir) {
    if (focus == FILES) {
      if (reading)
        scroll = max(0, scroll + step);
      else if (code == KEY_LEFT && strcmp(cwd, "/")) {
        current = 0;
        select_file();
      } else
        current = clamp(current + step, count - 1);
    } else if (focus == NOTES)
      cursor = clamp(cursor + step * ((code == KEY_UP || code == KEY_DOWN)
                                          ? max(1, (tile[NOTES].w - 16) / 6)
                                          : 1),
                     strlen(note));
    else {
      type(27);
      type('[');
      type(code == KEY_UP      ? 'A'
           : code == KEY_DOWN  ? 'B'
           : code == KEY_RIGHT ? 'C'
                               : 'D');
    }
  }
}
static const char *keys[2][4] = {
    {"1234567890", "qwertyuiop", "asdfghjkl/", "zxcvbnm.-:"},
    {"!@#$%^&*()", "QWERTYUIOP", "ASDFGHJKL?", "ZXCVBNM_+;"}};
static const char *special[] = {"Shift", "Ctrl",  "Sym", "Space",
                                "Del",   "Enter", "Hide"};
static const char *symbols = "~`|\\[]{}<>=,'\";?:+_$#@!%&*/()-^.,01234567";
static int sym;
static char keychar(int row, int i) {
  return sym ? symbols[row * 10 + i] : keys[shift][row][i];
}
static void tap(int x, int y, int rawx, int rawy) {
  dirty = 1;
  if (cal_step) {
    if (cal_step == 1) {
      ax = rawx;
      ay = rawy;
      cal_step = 2;
      return;
    }
    cal_step = 0;
    if (abs(rawx - ax) < 900 || abs(rawy - ay) < 900) {
      toast("Calibration cancelled");
      return;
    }
    cal[0] = ax - (rawx - ax) * 20 / 279;
    cal[1] = rawx + (rawx - ax) * 20 / 279;
    cal[2] = ay - (rawy - ay) * 20 / (height - 41);
    cal[3] = ay + (rawy - ay) * (500 - height) / (height - 41);
    FILE *f = fopen(calpath, "w");
    if (f) {
      fprintf(f, "%d %d %d %d\n", cal[0], cal[1], cal[2], cal[3]);
      fclose(f);
    }
    return;
  }
  if (menu >= 0) {
    int i = (y - (height - 260) / 2) / 20;
    if (x > 56 && x < 264 && y >= (height - 260) / 2 && i < COUNT(items))
      choose(i);
    else
      menu = -1;
    return;
  }
  if (keyboard && y >= height - 108) {
    int row = (y - height + 108) / 21;
    if (row < 4) {
      int c = keychar(row, x / 32);
      type(ctrl ? (c & 31) : c);
      shift = ctrl = 0;
    } else
      switch (x * 7 / 320) {
      case 0:
        shift = !shift;
        sym = 0;
        break;
      case 1:
        ctrl = !ctrl;
        break;
      case 2:
        sym = !sym;
        break;
      case 3:
        type(' ');
        break;
      case 4:
        type(127);
        break;
      case 5:
        type('\r');
        break;
      case 6:
        keyboard = action = 0;
        break;
      }
    return;
  }
  if (action) {
    int cy = (height - (keyboard ? 108 : 0)) / 2;
    if (y > cy + 4 && y < cy + 34 && x >= 160 && x < 295)
      type('\r');
    else
      action = keyboard = 0;
    return;
  }
  if (x < 22 && y < 22) {
    menu = 0;
    return;
  }
  for (int i = 0; i < N; i++) {
    Rect a = tile[i];
    if (x < a.x || x >= a.x + a.w || y < a.y || y >= a.y + a.h)
      continue;
    focus = i;
    if (i == FILES) {
      if (reading) {
        if (y < a.y + 25)
          reading = 0;
        else
          scroll = max(0, scroll + (y < a.y + a.h / 2 ? -4 : 4));
      } else if (y >= a.y + 24) {
        int j = first + (y - a.y - 24) / 17;
        if (j < count) {
          if (j == current)
            select_file();
          else
            current = j;
        }
      } else
        refresh();
    } else if (y < a.y + 24 && x >= a.x + a.w - 28)
      keyboard = !keyboard;
    else if (i == NOTES)
      keyboard = 1;
    else if (x >= a.x + a.w - 24) {
      Terminal *t = tty + i;
      t->offset = clamp(t->offset + (y < a.y + a.h / 2 ? 4 : -4), t->first);
    } else
      keyboard = 1;
    return;
  }
  menu = 0;
}

static void lines(Rect a, char *str, int editing) {
  int cols = (a.w - 16) / 6, rows = (a.h - 32) / 12;
  int cx = 0, cy = 0;
  if (cols < 1 || rows < 1)
    return;
  int end = editing ? cursor : (int)strlen(str);
  for (int i = 0; i < end; i++) {
    if (str[i] == '\n' || ++cx >= cols) {
      cx = 0;
      cy++;
    }
  }
  int skip =
      editing ? max(0, cy - rows + 1) : min(scroll, max(0, cy - rows + 1));
  if (!editing)
    scroll = skip;
  int y = a.y + 26 - 12 * skip;
  for (int i = 0, x = 0; y < a.y + a.h - 10; i++) {
    int show = y >= a.y + 26;
    if (show && editing && i == cursor && focus == NOTES)
      rect(a.x + 7 + x * 6, y, 2, 11, GOLD);
    if (!str[i])
      break;
    if (show && str[i] != '\n')
      text(a.x + 8 + x * 6, y, (char[]){str[i], 0}, FG);
    if (str[i] == '\n' || ++x >= cols) {
      x = 0;
      y += 12;
    }
  }
}
static void draw_files(Rect a) {
  int x = a.x + 7, y = a.y + 7;
  if (reading) {
    text(x, y, "< back", BLUE);
    text(x + 45, y, list[current].name, MUTED);
    lines(a, preview, 0);
    return;
  }
  const char *home = getenv("HOME");
  char name[820];
  if (home && strncmp(cwd, home, strlen(home)) == 0)
    snprintf(name, sizeof name, "~%s/", cwd + strlen(home));
  else
    snprintf(name, sizeof name, "%s%s", cwd, strcmp(cwd, "/") ? "/" : "");
  int width = (a.w - 14) / 6;
  text(x, y, name + max(0, (int)strlen(name) - width), CYAN);
  int rows = max(1, (a.h - 26) / 17);
  first = clamp(first, count - rows);
  if (current < first)
    first = current;
  if (current >= first + rows)
    first = current - rows + 1;
  for (int i = first; i < count && i < first + rows; i++) {
    int top = a.y + 24 + 17 * (i - first);
    if (i == current)
      rect(a.x + 4, top, a.w - 8, 16, SEL);
    if (list[i].dir) {
      rect(x + 2, top + 5, 10, 7, BLUE);
      rect(x + 2, top + 3, 5, 2, BLUE);
    } else {
      rect(x + 3, top + 3, 8, 10, MUTED);
      rect(x + 4, top + 5, 6, 1, BG);
      rect(x + 4, top + 8, 5, 1, BG);
    }
    text(x + 18, top + 3, list[i].name, list[i].dir ? BLUE : FG);
  }
}
static void draw_term(Rect a, int id) {
  Terminal *t = &tty[id];
  for (int y = 0; y < t->h; y++) {
    for (int x = 0; x < t->w; x++) {
      Cell c = t->data[t->first + y - t->offset][x];
      int px = a.x + 7 + x * 6, py = a.y + 7 + y * 11;
      if (c.paper)
        rect(px, py, 6, 11, ansi[c.paper]);
      if (c.ch)
        text(px, py, (char[]){c.ch, 0}, ansi[c.ink]);
    }
  }
  if (id == TERM && a.w >= 290 && t->h >= 8 && t->first == t->offset &&
      t->data[0][2].ch == 'P' && t->data[2][0].ch == 'L') {
    int x = a.x + 12, y = a.y + 10;
    rect(a.x + 2, a.y + 2, a.w - 4, 78, BG);
    liftoff(x, y);
    text(x + 101, y + 3, "Palm T3 Omarchy", BLUE);
    text(x + 101, y + 20, info.release, FG);
    text(x + 101, y + 34, info.machine, GREEN);
    text(x + 155, y + 34, fb ? "Tungsten T3" : "Host preview", MUTED);
    text(x + 101, y + 51,
         getenv("T3_RECOVERY") ? "RAM only  /  SD unavailable"
                               : "Voice  Menu    + D-pad  Focus",
         getenv("T3_RECOVERY") ? RED : CYAN);
  }
  if (focus == id && !t->offset)
    rect(a.x + 7 + min(t->x, t->w - 1) * 6, a.y + 7 + t->y * 11, 5, 10, BLUE);
  if (t->offset)
    text(a.x + a.w - 42, a.y + 6, "scroll", GOLD);
}
static void render(void) {
  layout();
  clip = (Rect){0, 0, 320, 480};
  rect(0, 0, 320, 480, BASE);
  for (int i = 0; i < N; i++) {
    Rect a = tile[i];
    if (!a.w)
      continue;
    clip = a;
    rect(a.x, a.y, a.w, a.h, i == focus ? BLUE : EDGE);
    clip = (Rect){a.x + 1, a.y + 1, a.w - 2, a.h - 2};
    rect(clip.x, clip.y, clip.w, clip.h, BG);
    if (i == FILES)
      draw_files(a);
    else if (i == NOTES) {
      text(a.x + 8, a.y + 7, modified ? "desk.txt *" : "desk.txt", GOLD);
      lines(a, note, 1);
    } else
      draw_term(a, i);
  }
  clip = (Rect){0, 0, 320, height};
  // Three tiny panes mark the menu, leaving all of the workspace to
  // applications.
  rect(0, 0, 17, 17, BLUE);
  rect(3, 3, 4, 11, BASE);
  rect(9, 3, 5, 4, BASE);
  rect(9, 9, 5, 5, BASE);
  if (keyboard) {
    for (int i = 0; i < 40; i++) {
      int x = i % 10 * 32, y = height - 108 + i / 10 * 21;
      rect(x + 1, y, 30, 19, SEL);
      text(x + 13, y + 4, (char[]){keychar(i / 10, i % 10), 0}, FG);
    }
    for (int i = 0; i < 7; i++) {
      int x = i * 320 / 7;
      Pixel c =
          (i == 0 && shift) || (i == 1 && ctrl) || (i == 2 && sym) ? BLUE : SEL;
      rect(x + 1, height - 24, 44, 22, c);
      text(x + 23 - 3 * strlen(special[i]), height - 18, special[i],
           c == BLUE ? BASE : CYAN);
    }
  }
  if (menu >= 0) {
    int y = (height - 260) / 2;
    rect(52, y - 25, 216, 310, BLUE);
    rect(53, y - 24, 214, 308, BG);
    text(65, y - 17, "OMARCHY", BLUE);
    char batt[25] = "Tungsten T3";
    if (millivolts >= 2500 && millivolts <= 4500)
      snprintf(batt, sizeof batt, "BAT %d mV", millivolts);
    text(182, y - 17, batt, MUTED);
    for (int i = 0; i < COUNT(items); i++) {
      if (i == menu)
        rect(57, y + i * 20, 206, 20, SEL);
      text(69, y + i * 20 + 5,
           i == 3 && keyboard ? "Hide keyboard"
           : i == 4 && full   ? "Restore tiles"
                              : items[i],
           i == menu ? CYAN
           : i == 12 ? RED
                     : FG);
    }
    text(67, y + 266, "Voice + arrows   Focus tile", MUTED);
  }
  if (action) {
    int y = (height - (keyboard ? 108 : 0)) / 2;
    rect(24, y - 42, 272, 80, GOLD);
    rect(25, y - 41, 270, 78, BG);
    text(33, y - 33,
         action == 13   ? "Restart and return to Palm OS?"
         : action == 10 ? "Delete selected file?"
         : action == 8  ? "Copy as"
                        : "Rename to",
         GOLD);
    clip = (Rect){32, y - 17, 250, 12};
    text(33, y - 16,
         action == 13   ? "Save and reset"
         : action == 10 ? list[current].name
                        : edit,
         FG);
    clip = (Rect){0, 0, 320, height};
    text(54, y + 14, "Cancel", FG);
    text(198, y + 14, "Confirm", CYAN);
  }
  if (cal_step) {
    rect(0, 0, 320, height, BASE);
    int x = cal_step == 1 ? 20 : 299, y = cal_step == 1 ? 20 : height - 21;
    rect(x - 9, y, 19, 1, BLUE);
    rect(x, y - 9, 1, 19, BLUE);
    text(88, height / 2, "Tap the blue crosshair", FG);
  }
  if (until) {
    rect(4, height - 25, 312, 21, SEL);
    text(9, height - 20, msg, GOLD);
  }
  if (fb) {
    for (int y = 0; y < 480; y++)
      if (redraw || memcmp(frame[y], old[y], 640)) {
        memcpy(fb + y * pitch, frame[y], 640);
        memcpy(old[y], frame[y], 640);
      }
    redraw = 0;
  }
  dirty = 0;
}
static void capture(const char *file) {
  FILE *f = fopen(file, "wb");
  if (!f) {
    perror(file);
    exit(1);
  }
  fprintf(f, "P6\n320 %d\n255\n", height);
  for (int y = 0; y < height; y++)
    for (int x = 0; x < 320; x++) {
      Pixel p = frame[y][x];
      fputc((p >> 11) * 255 / 31, f);
      fputc(((p >> 5) & 63) * 255 / 63, f);
      fputc((p & 31) * 255 / 31, f);
    }
  fclose(f);
}
static void events(int fd) {
  static int rx, ry, pressed, down;
  struct input_event ev[32];
  ssize_t n = read(fd, ev, sizeof ev);
  for (int i = 0; i < n / (int)sizeof(*ev); i++) {
    unsigned c = ev[i].code;
    int v = ev[i].value;
    if (ev[i].type == EV_KEY) {
      if (c == BTN_TOUCH)
        down = v;
      else
        key(c, v);
    } else if (ev[i].type == EV_ABS) {
      if (c == ABS_X && v)
        rx = v;
      if (c == ABS_Y && v)
        ry = v;
    } else if (ev[i].type == EV_SYN) {
      // The TSC2101 can briefly report coordinates from different scans.
      // Commit once on release using the last nonzero pair.
      if (!down && pressed && rx && ry) {
        int x = (rx - cal[0]) * 319 / (cal[1] - cal[0]),
            y = (ry - cal[2]) * 479 / (cal[3] - cal[2]);
        tap(clamp(x, 319), clamp(y, height - 1), rx, ry);
      }
      pressed = down;
    }
  }
}
static int hardware(struct pollfd *fds) {
  struct fb_var_screeninfo v;
  struct fb_fix_screeninfo f;
  int fd = open("/dev/fb0", O_RDWR | O_CLOEXEC);
  if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) ||
      ioctl(fd, FBIOGET_FSCREENINFO, &f) || v.xres != 320 || v.yres != 480 ||
      v.bits_per_pixel != 16 || f.line_length < 640 ||
      f.smem_len < 480 * f.line_length) {
    fprintf(stderr, "T3: expected 320x480 RGB565 framebuffer\n");
    exit(1);
  }
  pitch = f.line_length / 2;
  fb = mmap(NULL, 480 * f.line_length, PROT_READ | PROT_WRITE, MAP_SHARED, fd,
            0);
  if (fb == MAP_FAILED) {
    perror("fb mmap");
    exit(1);
  }
  close(fd);
  int vt = open("/dev/tty1", O_RDWR | O_CLOEXEC);
  if (vt >= 0) {
    ioctl(vt, KDSETMODE, KD_GRAPHICS);
    close(vt);
  }
  height = read_int("/sys/module/palmtt3_buttons/parameters/slider_open", 1)
               ? 480
               : 320;
  int n = 0;
  for (int i = 0; i < 6; i++) {
    char path[64];
    snprintf(path, sizeof path, "/dev/input/event%d", i);
    fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd >= 0)
      fds[n++] = (struct pollfd){fd, POLLIN, 0};
  }
  fprintf(stderr, "T3: RGB565 display ready, %d input devices\n", n);
  return n;
}
static void pump(int id) {
  char buf[2048];
  Terminal *t = tty + id;
  ssize_t n = read(t->master, buf, sizeof buf);
  if (n <= 0) {
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
      return;
    term_close(t);
    toast("Shell exited. Enter to reopen");
    return;
  }
  for (int j = 0; j < n; j++)
    term_feed(t, buf[j]);
  dirty = 1;
}
static void welcome(void) {
  uname(&info);
  char s[360];
  snprintf(s, sizeof s,
           "  \033[34mPalm T3 Omarchy\033[0m\r\n\r\n\033[36m%s\033[0m  "
           "%.28s\r\n\033[32m%s\033[0m  %s\r\n\r\nVoice   Menu   |   Voice + "
           "arrows   Focus\r\n\r\n",
           info.sysname, info.release, info.machine,
           fb ? "Tungsten T3" : "Host preview");
  for (char *p = s; *p; p++)
    term_feed(tty + TERM, *p);
}
int main(int argc, char **argv) {
  signal(SIGCHLD, SIG_IGN);
  signal(SIGPIPE, SIG_IGN);
  struct pollfd fds[8];
  int preview_mode = argc == 2 && !strcmp(argv[1], "--preview");
  int inputs = preview_mode ? 0 : hardware(fds);
  if (!getcwd(cwd, sizeof cwd))
    return 1;
  mkdir("Notes", 0755);
  FILE *f = fopen("Notes/desk.txt", "r");
  if (f) {
    cursor = fread(note, 1, sizeof(note) - 1, f);
    notes_locked = fgetc(f) != EOF || ferror(f) || cursor != (int)strlen(note);
    fclose(f);
  }
  f = fopen(calpath, "r");
  if (f) {
    int a, b, c, d;
    if (fscanf(f, "%d%d%d%d", &a, &b, &c, &d) == 4 && a >= -4096 && a < 8192 &&
        b >= -4096 && b < 8192 && c >= -4096 && c < 8192 && d >= -4096 &&
        d < 8192 && a != b && c != d) {
      cal[0] = a;
      cal[1] = b;
      cal[2] = c;
      cal[3] = d;
    }
    fclose(f);
  }
  refresh();
  for (int i = 0; i < N; i++)
    tty[i].master = -1;
  focus_tile(TERM);
  layout();
  welcome();
  if (preview_mode) {
    for (int i = 0; i < 4; i++) {
      struct pollfd p = {tty[0].master, POLLIN, 0};
      if (poll(&p, 1, 100) > 0)
        pump(0);
    }
    render();
    capture("open.ppm");
    key(KEY_F3, 1);
    render();
    capture("closed.ppm");
    key(KEY_F7, 1);
    key(KEY_F7, 0);
    render();
    capture("menu.ppm");
    key(KEY_F7, 1);
    key(KEY_F7, 0);
    key(KEY_F4, 1);
    choose(2);
    choose(3);
    render();
    capture("keys.ppm");
    term_close(tty);
    return 0;
  }
  long last = millis(), tick = last;
  int asleep = 0;
  for (;;) {
    if (dirty)
      render();
    int countfd = inputs, ids[8];
    for (int i = 0; i < N; i++)
      if (tty[i].master >= 0) {
        ids[countfd] = i;
        fds[countfd++] = (struct pollfd){tty[i].master, POLLIN, 0};
      }
    if (poll(fds, countfd, modified || until ? 150 : 1000) < 0 &&
        errno != EINTR)
      return 1;
    long now = millis();
    if (now < tick) {
      last = tick = now;
      save_at = until = now;
    }
    for (int i = 0; i < countfd; i++)
      if (fds[i].revents) {
        if (i < inputs) {
          last = now;
          if (asleep) {
            power(brightness);
            asleep = 0;
          }
          events(fds[i].fd);
        } else
          pump(ids[i]);
      }
    if (modified && now >= save_at) {
      save_note();
      dirty = 1;
    }
    if (until && now >= until) {
      until = 0;
      dirty = 1;
    }
    if (now - tick > 5000) {
      tick = now;
      millivolts =
          read_int("/sys/module/tsc2101_meas/parameters/battery_mv", 0);
      if (menu >= 0)
        dirty = 1;
      if (!reading && !action && focus == FILES) {
        refresh();
        dirty = 1;
      }
      if (!asleep && now - last > 60000) {
        power(15);
        asleep = 1;
      }
    }
  }
}
