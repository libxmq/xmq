/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* A small character UI in the style of the DOS menus: a screen of cells drawn with ANSI escapes,
   windows with double line borders and shadows, buttons, and the keyboard in raw mode (termios).
   Draw the whole scene into the back buffer, then tui_flush writes only the cells that changed. */

#ifndef TUI_H
#define TUI_H

#include<stdbool.h>

/* The 16 colors in the order of the DOS palette. */
enum
{
    TUI_BLACK, TUI_BLUE, TUI_GREEN, TUI_CYAN, TUI_RED, TUI_MAGENTA, TUI_BROWN, TUI_LIGHTGRAY,
    TUI_DARKGRAY, TUI_LIGHTBLUE, TUI_LIGHTGREEN, TUI_LIGHTCYAN, TUI_LIGHTRED, TUI_LIGHTMAGENTA, TUI_YELLOW, TUI_WHITE
};

/* Keys returned by tui_key besides plain bytes (letters, digits, 9 for tab). */
enum
{
    TUI_KEY_NONE = 0,
    TUI_KEY_ENTER = 13,
    TUI_KEY_ESC = 27,
    TUI_KEY_BACKSPACE = 127,
    TUI_KEY_UP = 0x1000, TUI_KEY_DOWN, TUI_KEY_LEFT, TUI_KEY_RIGHT,
    TUI_KEY_HOME, TUI_KEY_END, TUI_KEY_PGUP, TUI_KEY_PGDN, TUI_KEY_SHIFT_TAB,
    TUI_KEY_RESIZE
};

/** Enter raw mode and the alternate screen. False if stdin or stdout is not a terminal. */
bool tui_start(void);
/** Leave raw mode and the alternate screen, show the cursor. Safe to call more than once. */
void tui_stop(void);

int tui_width(void);
int tui_height(void);

/** Fill a rectangle with one character (utf8) in the colors. */
void tui_fill(int x, int y, int w, int h, const char *ch, int fg, int bg);
/** Write a utf8 string from x, one cell per code point, cut at max cells (or the screen). Returns the cells written. */
int tui_text(int x, int y, const char *s, int max, int fg, int bg);
/** Darken the cells (dark gray on black), as the shadow of a window or button. */
void tui_shade(int x, int y, int w, int h);
/** A window: its shadow (two columns right, one row below), the background and a double line border
    with the title centered in the top line. */
void tui_window(int x, int y, int w, int h, const char *title, int fg, int bg);
/** A horizontal single line inside a window, joined to its double border. */
void tui_separator(int x, int y, int w, int fg, int bg);
/** A button like [ OK ] with a half block shadow on the background bg. The hotkey (the character after ~
    in the label, eg "~O~K") is highlighted. Returns the width of the button without its shadow. */
int tui_button(int x, int y, const char *label, bool focused, int bg);
/** The width of a button with this label. */
int tui_button_width(const char *label);
/** Write a label where the text between ~ is the hotkey, highlighted in hot_fg. Returns the cells written. */
int tui_hot_text(int x, int y, const char *s, int max, int fg, int hot_fg, int bg);

/** Write the changed cells to the terminal. */
void tui_flush(void);
/** Wait for a key, at most timeout_ms (-1 waits forever). TUI_KEY_NONE on timeout, TUI_KEY_RESIZE when the
    terminal changed size (the buffers are already resized, redraw everything). */
int tui_key(int timeout_ms);

#endif
