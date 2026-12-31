// SPDX-License-Identifier: GPL-2.0-only
#define main desktop_main
#include "../gui/desktop.c"
#undef main
#include <assert.h>

static void select_named(const char *name) {
  for (current = 0; current < count; ++current)
    if (!strcmp(list[current].name, name))
      return;
  assert(0 && "Missing file");
}

int main(void) {
  char scratch[] = "/tmp/palmt3-XXXXXX";
  assert(mkdtemp(scratch) && !chdir(scratch));
  assert(getcwd(cwd, sizeof cwd));
  assert(!mkdir("Notes", 0700));
  for (int i = 0; i < N; i++)
    tty[i].master = -1;
  signal(SIGCHLD, SIG_IGN);
  focus_tile(TERM);
  assert(tty[0].master >= 0);
  render();
  assert(tile[NOTES].y + tile[NOTES].h == 475);
  const char *cmd = "echo $((167 * 3))\r";
  while (*cmd)
    type(*cmd++);
  int result = 0;
  for (int i = 0; i < 25 && !result; i++) {
    struct pollfd p = {tty[0].master, POLLIN, 0};
    if (poll(&p, 1, 100) > 0)
      pump(0);
    for (int j = 0; j < tty[0].h; j++) {
      Cell *r = tty[0].data[j];
      if (r[0].ch == '5' && r[1].ch == '0' && r[2].ch == '1')
        result = 1;
    }
  }
  assert(result);
  key(KEY_F7, 1);
  key(KEY_DOWN, 1);
  key(KEY_F7, 0);
  assert(focus == FILES && menu < 0);
  key(KEY_F7, 1);
  key(KEY_RIGHT, 1);
  key(KEY_F7, 0);
  assert(focus == NOTES);
  tap(204, 300, 0, 0);
  assert(keyboard);
  tap(16, 403, 0, 0);
  type('!');
  type(127);
  assert(!strcmp(note, "q") && save_note());
  assert(!chdir("Notes") && getcwd(cwd, sizeof cwd) && !chdir(".."));
  choose(1);
  select_named("desk.txt");
  select_file();
  assert(reading && !strcmp(preview, "q"));
  type(27);
  choose(7);
  type('a');
  type('\r');
  select_named("a");
  choose(8);
  type('b');
  type('\r');
  select_named("b");
  choose(9);
  key(KEY_ENTER, 2);
  assert(!access("Notes/b", F_OK));
  key(KEY_ENTER, 1);
  key(KEY_ENTER, 0);
  assert(access("Notes/b", F_OK));
  key(KEY_F3, 1);
  render();
  assert(height == 320 && tile[NOTES].y + tile[NOTES].h == 315);
  choose(0);
  assert(panes == 4 && tty[EXTRA].master >= 0);
  for (int i = 0; i < 512; i++) {
    term_feed(&tty[EXTRA], 'A');
    term_feed(&tty[EXTRA], '\n');
    if (i % 71 == 0) {
      choose(5);
      choose(3);
      render();
    }
  }
  choose(6);
  assert(panes == 3);
  // Closed slider, D-pad navigation and theme persistence.
  tap(8, 8, 0, 0);
  key(KEY_DOWN, 1);
  assert(menu == 3 && page == GRID);
  key(KEY_ENTER, 1);
  key(KEY_ENTER, 0);
  assert(page == PALETTES);
  for (int i = 0; i < COUNT(themes); i++) {
    render();
    tap(120, grid_top() + i * row_height() + 10, 0, 0);
    assert(page == GRID && theme == i && read_int(".theme", -1) == i);
    render();
    tap(60, 180, 0, 0);
  }
  assert(!unlink(".theme"));
  tap(20, 308, 0, 0);
  assert(page == GRID && menu == 3);
  key(KEY_RIGHT, 1);
  key(KEY_ENTER, 1);
  key(KEY_ENTER, 0);
  assert(demo && menu < 0);
  int previous = focus;
  for (phase = 0; phase < 128; phase++) {
    if (phase == 64)
      key(KEY_F4, 1);
    render();
  }
  assert(height == 480 && demo);
  tap(160, 180, 0, 0);
  assert(!demo && focus == previous);
  tap(8, 8, 0, 0);
  tap(260, 290, 0, 0);
  assert(page == TOOLS);
  key(KEY_UP, 1);
  key(KEY_ENTER, 1);
  key(KEY_ENTER, 0);
  assert(action == 13);
  key(KEY_LEFT, 1);
  assert(!action);
  for (int t = 0; t <= 256; t++)
    assert(!(blend(RGB(0xff0000), 0, t) & 31));
  term_close(tty);
  assert(!unlink("Notes/desk.txt") && !rmdir("Notes") && !chdir("/") &&
         !rmdir(scratch));
  puts("PTY, keyboard, focus, notes, file actions, slider, scrollback, "
       "launcher, themes and demo "
       "passed");
}
