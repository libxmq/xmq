/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* The window layer of the test UI, see tui.h. */

#define _DEFAULT_SOURCE
#include"tui.h"

#include<errno.h>
#include<poll.h>
#include<signal.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<sys/ioctl.h>
#include<termios.h>
#include<unistd.h>

typedef struct
{
    char ch[5];          // One code point in utf8, NUL terminated.
    unsigned char fg, bg;
} Cell;

static Cell *back_ = NULL, *front_ = NULL;
static int width_ = 0, height_ = 0;
static bool started_ = false, full_redraw_ = true;
static struct termios saved_;
static volatile sig_atomic_t resized_ = 0;

static void on_winch(int sig)
{
    (void)sig;
    resized_ = 1;
}

static void on_term(int sig)
{
    tui_stop();
    signal(sig, SIG_DFL);
    raise(sig);
}

static void write_all(const char *s, size_t len)
{
    while (len > 0)
    {
        ssize_t n = write(1, s, len);
        if (n < 0)
        {
            if (errno == EINTR) continue;
            return;
        }
        s += n;
        len -= (size_t)n;
    }
}

static void resize_buffers(void)
{
    struct winsize ws;
    int w = 80, h = 25;
    if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0)
    {
        w = ws.ws_col;
        h = ws.ws_row;
    }
    width_ = w;
    height_ = h;
    free(back_);
    free(front_);
    back_ = (Cell*)calloc((size_t)w * h, sizeof(Cell));
    front_ = (Cell*)calloc((size_t)w * h, sizeof(Cell));
    full_redraw_ = true;
}

bool tui_start(void)
{
    if (!isatty(0) || !isatty(1)) return false;
    if (tcgetattr(0, &saved_) != 0) return false;
    struct termios raw = saved_;
    raw.c_iflag &= ~(unsigned)(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    raw.c_oflag &= ~(unsigned)OPOST;
    raw.c_cflag |= CS8;
    raw.c_lflag &= ~(unsigned)(ECHO | ICANON | IEXTEN | ISIG);
    raw.c_cc[VMIN] = 1;
    raw.c_cc[VTIME] = 0;
    if (tcsetattr(0, TCSAFLUSH, &raw) != 0) return false;
    started_ = true;
    atexit(tui_stop);
    signal(SIGTERM, on_term);
    signal(SIGHUP, on_term);
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_winch;
    sigaction(SIGWINCH, &sa, NULL);
    // The alternate screen, no cursor, no line wrap.
    const char *init = "\033[?1049h\033[?25l\033[?7l\033[2J";
    write_all(init, strlen(init));
    resize_buffers();
    return true;
}

void tui_stop(void)
{
    if (!started_) return;
    started_ = false;
    const char *done = "\033[0m\033[?7h\033[?25h\033[?1049l";
    write_all(done, strlen(done));
    tcsetattr(0, TCSAFLUSH, &saved_);
}

int tui_width(void)
{
    return width_;
}

int tui_height(void)
{
    return height_;
}

static Cell *cell(int x, int y)
{
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return NULL;
    return &back_[(size_t)y * width_ + x];
}

/** The length of the utf8 sequence that starts with c. */
static int utf8_len(unsigned char c)
{
    if (c < 0x80) return 1;
    if ((c & 0xe0) == 0xc0) return 2;
    if ((c & 0xf0) == 0xe0) return 3;
    if ((c & 0xf8) == 0xf0) return 4;
    return 1;
}

static void set_cell(int x, int y, const char *ch, int len, int fg, int bg)
{
    Cell *c = cell(x, y);
    if (!c) return;
    if (len > 4) len = 4;
    memcpy(c->ch, ch, (size_t)len);
    c->ch[len] = 0;
    c->fg = (unsigned char)fg;
    c->bg = (unsigned char)bg;
}

void tui_fill(int x, int y, int w, int h, const char *ch, int fg, int bg)
{
    int len = utf8_len((unsigned char)ch[0]);
    for (int j = y; j < y + h; j++)
    {
        for (int i = x; i < x + w; i++) set_cell(i, j, ch, len, fg, bg);
    }
}

int tui_text(int x, int y, const char *s, int max, int fg, int bg)
{
    int n = 0;
    while (*s && n < max)
    {
        int len = utf8_len((unsigned char)*s);
        for (int k = 1; k < len; k++)
        {
            if (!s[k])
            {
                len = k;
                break;
            }
        }
        set_cell(x + n, y, s, len, fg, bg);
        s += len;
        n++;
    }
    return n;
}

int tui_hot_text(int x, int y, const char *s, int max, int fg, int hot_fg, int bg)
{
    int n = 0;
    bool hot = false;
    while (*s && n < max)
    {
        if (*s == '~')
        {
            hot = !hot;
            s++;
            continue;
        }
        int len = utf8_len((unsigned char)*s);
        set_cell(x + n, y, s, len, hot ? hot_fg : fg, bg);
        s += len;
        n++;
    }
    return n;
}

void tui_shade(int x, int y, int w, int h)
{
    for (int j = y; j < y + h; j++)
    {
        for (int i = x; i < x + w; i++)
        {
            Cell *c = cell(i, j);
            if (!c) continue;
            c->fg = TUI_DARKGRAY;
            c->bg = TUI_BLACK;
            if (!c->ch[0]) strcpy(c->ch, " ");
        }
    }
}

void tui_window(int x, int y, int w, int h, const char *title, int fg, int bg)
{
    tui_shade(x + 2, y + h, w, 1);
    tui_shade(x + w, y + 1, 2, h);
    tui_fill(x, y, w, h, " ", fg, bg);
    tui_fill(x + 1, y, w - 2, 1, "═", fg, bg);
    tui_fill(x + 1, y + h - 1, w - 2, 1, "═", fg, bg);
    tui_fill(x, y + 1, 1, h - 2, "║", fg, bg);
    tui_fill(x + w - 1, y + 1, 1, h - 2, "║", fg, bg);
    tui_text(x, y, "╔", 1, fg, bg);
    tui_text(x + w - 1, y, "╗", 1, fg, bg);
    tui_text(x, y + h - 1, "╚", 1, fg, bg);
    tui_text(x + w - 1, y + h - 1, "╝", 1, fg, bg);
    if (title && *title)
    {
        char t[256];
        snprintf(t, sizeof(t), " %s ", title);
        int len = 0;
        for (const char *p = t; *p; p += utf8_len((unsigned char)*p)) len++;
        if (len > w - 4) len = w - 4;
        tui_text(x + (w - len) / 2, y, t, len, TUI_WHITE, bg);
    }
}

void tui_separator(int x, int y, int w, int fg, int bg)
{
    tui_fill(x + 1, y, w - 2, 1, "─", fg, bg);
    tui_text(x, y, "╟", 1, fg, bg);
    tui_text(x + w - 1, y, "╢", 1, fg, bg);
}

int tui_button_width(const char *label)
{
    int n = 0;
    for (const char *p = label; *p; p += utf8_len((unsigned char)*p))
    {
        if (*p != '~') n++;
    }
    return n + 4;
}

int tui_button(int x, int y, const char *label, bool focused, int bg)
{
    int w = tui_button_width(label);
    int face = focused ? TUI_LIGHTGREEN : TUI_GREEN;
    tui_fill(x, y, w, 1, " ", TUI_BLACK, face);
    tui_text(x, y, focused ? "►" : " ", 1, TUI_WHITE, face);
    tui_hot_text(x + 2, y, label, w - 4, focused ? TUI_WHITE : TUI_BLACK, TUI_YELLOW, face);
    tui_text(x + w - 1, y, focused ? "◄" : " ", 1, TUI_WHITE, face);
    // The shadow, half blocks so that the button looks raised.
    tui_text(x + w, y, "▄", 1, TUI_BLACK, bg);
    tui_fill(x + 1, y + 1, w, 1, "▀", TUI_BLACK, bg);
    return w;
}

/* DOS color index to the ANSI color number. */
static const int ansi_[8] = { 0, 4, 2, 6, 1, 5, 3, 7 };

static void sgr(char *buf, size_t *pos, size_t cap, int fg, int bg)
{
    int f = (fg & 8 ? 90 : 30) + ansi_[fg & 7];
    int b = (bg & 8 ? 100 : 40) + ansi_[bg & 7];
    *pos += (size_t)snprintf(buf + *pos, cap - *pos, "\033[%d;%dm", f, b);
}

void tui_flush(void)
{
    size_t cap = (size_t)width_ * height_ * 32 + 64, pos = 0;
    char *buf = (char*)malloc(cap);
    int cur_fg = -1, cur_bg = -1, cur_x = -1, cur_y = -1;
    if (full_redraw_)
    {
        pos += (size_t)snprintf(buf + pos, cap - pos, "\033[0m\033[2J");
    }
    for (int y = 0; y < height_; y++)
    {
        for (int x = 0; x < width_; x++)
        {
            Cell *b = &back_[(size_t)y * width_ + x];
            Cell *f = &front_[(size_t)y * width_ + x];
            if (!b->ch[0]) strcpy(b->ch, " ");
            if (!full_redraw_ && !strcmp(b->ch, f->ch) && b->fg == f->fg && b->bg == f->bg) continue;
            if (cur_x != x || cur_y != y) pos += (size_t)snprintf(buf + pos, cap - pos, "\033[%d;%dH", y + 1, x + 1);
            if (b->fg != cur_fg || b->bg != cur_bg)
            {
                sgr(buf, &pos, cap, b->fg, b->bg);
                cur_fg = b->fg;
                cur_bg = b->bg;
            }
            size_t len = strlen(b->ch);
            memcpy(buf + pos, b->ch, len);
            pos += len;
            *f = *b;
            cur_x = x + 1;
            cur_y = y;
        }
    }
    full_redraw_ = false;
    write_all(buf, pos);
    free(buf);
}

// A byte read after an Esc that did not start an escape sequence, returned by the next tui_key.
static int pending_ = -1;

static int read_byte(int timeout_ms)
{
    struct pollfd p = { 0, POLLIN, 0 };
    int r = poll(&p, 1, timeout_ms);
    if (r <= 0) return -1;
    unsigned char c;
    if (read(0, &c, 1) != 1) return -1;
    return c;
}

int tui_key(int timeout_ms)
{
    if (resized_)
    {
        resized_ = 0;
        resize_buffers();
        return TUI_KEY_RESIZE;
    }
    if (pending_ >= 0)
    {
        int c = pending_;
        pending_ = -1;
        if (c == '\r' || c == '\n') return TUI_KEY_ENTER;
        if (c == 8 || c == 127) return TUI_KEY_BACKSPACE;
        return c;
    }
    struct pollfd p = { 0, POLLIN, 0 };
    int r = poll(&p, 1, timeout_ms);
    if (r < 0 && errno == EINTR && resized_)
    {
        resized_ = 0;
        resize_buffers();
        return TUI_KEY_RESIZE;
    }
    if (r <= 0) return TUI_KEY_NONE;
    int c = read_byte(0);
    if (c < 0) return TUI_KEY_NONE;
    if (c == '\r' || c == '\n') return TUI_KEY_ENTER;
    if (c == 8 || c == 127) return TUI_KEY_BACKSPACE;
    if (c != 27) return c;
    // An escape sequence, or the Esc key alone.
    int c2 = read_byte(40);
    if (c2 < 0) return TUI_KEY_ESC;
    if (c2 == 'O')
    {
        int c3 = read_byte(40);
        switch (c3)
        {
        case 'A': return TUI_KEY_UP;
        case 'B': return TUI_KEY_DOWN;
        case 'C': return TUI_KEY_RIGHT;
        case 'D': return TUI_KEY_LEFT;
        case 'H': return TUI_KEY_HOME;
        case 'F': return TUI_KEY_END;
        default: return TUI_KEY_NONE;
        }
    }
    if (c2 != '[')
    {
        // Esc followed by an ordinary key: both are keys.
        pending_ = c2;
        return TUI_KEY_ESC;
    }
    char params[16];
    int n = 0, fin = -1;
    while (n < (int)sizeof(params) - 1)
    {
        int c3 = read_byte(40);
        if (c3 < 0) break;
        if (c3 >= 0x40 && c3 <= 0x7e)
        {
            fin = c3;
            break;
        }
        params[n++] = (char)c3;
    }
    params[n] = 0;
    switch (fin)
    {
    case 'A': return TUI_KEY_UP;
    case 'B': return TUI_KEY_DOWN;
    case 'C': return TUI_KEY_RIGHT;
    case 'D': return TUI_KEY_LEFT;
    case 'H': return TUI_KEY_HOME;
    case 'F': return TUI_KEY_END;
    case 'Z': return TUI_KEY_SHIFT_TAB;
    case '~':
        if (!strcmp(params, "1") || !strcmp(params, "7")) return TUI_KEY_HOME;
        if (!strcmp(params, "4") || !strcmp(params, "8")) return TUI_KEY_END;
        if (!strcmp(params, "5")) return TUI_KEY_PGUP;
        if (!strcmp(params, "6")) return TUI_KEY_PGDN;
        return TUI_KEY_NONE;
    default:
        return TUI_KEY_NONE;
    }
}
