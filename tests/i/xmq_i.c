/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* xmq-i, the test UI started by make i: a main menu that runs the make targets of the build, captured in a
   window with the elapsed time and the last lines of the output. The full output is saved in build/i/logs/,
   the settings (the number of cores given to make -j, default all) in build/i/settings.xmq. */

#define _DEFAULT_SOURCE
#include"tui.h"

#include<errno.h>
#include<fcntl.h>
#include<signal.h>
#include<stdio.h>
#include<stdlib.h>
#include<string.h>
#include<sys/stat.h>
#include<sys/time.h>
#include<sys/wait.h>
#include<time.h>
#include<unistd.h>

#define SETTINGS_FILE "build/i/settings.xmq"
#define LOG_DIR "build/i/logs"

typedef struct
{
    const char *label;  // The text in the menu, the character between ~ is the hotkey.
    const char *target; // The make target, NULL for a separator or an action.
    const char *help;   // Shown in the status line.
} MenuItem;

static const MenuItem build_menu_[] =
{
    { "Build ~a~ll", "all", "release, dist, xmqj, xmq_node_package, libxmq_wasm and libxmq_lite_package (needs emcc, npm, maven)" },
    { "Build ~r~elease", "release", "The release xmq, libxmq.a and libxmq.so for every configured host" },
    { "Build ~x~mq", "xmq", "Only the release command line xmq" },
    { "Build ~l~ibxmq", "libxmq", "Only the release library libxmq.a and libxmq.so" },
    { "Build ~d~ebug", "debug", "The debug build" },
    { "Build a~s~an", "asan", "The build with AddressSanitizer" },
    { "Build dis~t~", "dist", "Regenerate the amalgamation dist/xmq.c and dist/xmq.h, build the dist examples" },
    { "Build xmq~j~", "xmqj", "The Java command line build/xmqj" },
    { "~G~enerate parsers", "generate_parsers", "Regenerate the committed parsers and command tables" },
    { NULL, NULL, NULL },
    { "S~e~ttings...", NULL, "The number of cores given to make -j" },
    { "~Q~uit", NULL, "Leave xmq-i" },
};
#define NUM_ITEMS ((int)(sizeof(build_menu_) / sizeof(build_menu_[0])))

static int cores_ = 0;     // From the settings, 0 means all.
static int all_cores_ = 1; // The number of online processors.

// Settings //////////////////////////////////////////////////////////////////////////////

static void mkdirs(const char *path)
{
    char p[512];
    snprintf(p, sizeof(p), "%s", path);
    for (char *s = p + 1; *s; s++)
    {
        if (*s == '/')
        {
            *s = 0;
            mkdir(p, 0755);
            *s = '/';
        }
    }
    mkdir(p, 0755);
}

static int used_cores(void)
{
    return cores_ > 0 ? cores_ : all_cores_;
}

static void load_settings(void)
{
    FILE *f = fopen(SETTINGS_FILE, "r");
    if (!f) return;
    char line[256];
    while (fgets(line, sizeof(line), f))
    {
        char *p = strstr(line, "cores");
        int n;
        if (p && sscanf(p, "cores = %d", &n) == 1 && n >= 0) cores_ = n;
    }
    fclose(f);
}

static void save_settings(void)
{
    mkdirs("build/i");
    FILE *f = fopen(SETTINGS_FILE, "w");
    if (!f) return;
    fprintf(f, "// The settings of xmq-i, the test UI. cores = 0 uses all cores.\n");
    fprintf(f, "settings {\n    cores = %d\n}\n", cores_);
    fclose(f);
}

// Drawing ///////////////////////////////////////////////////////////////////////////////

static void draw_desktop(const char *status)
{
    int w = tui_width(), h = tui_height();
    tui_fill(0, 0, w, h, "░", TUI_LIGHTGRAY, TUI_BLUE);
    tui_fill(0, 0, w, 1, " ", TUI_BLACK, TUI_LIGHTGRAY);
    tui_text(1, 0, "xmq-i", 5, TUI_RED, TUI_LIGHTGRAY);
    tui_text(7, 0, "the libxmq build and test center", w - 8, TUI_BLACK, TUI_LIGHTGRAY);
    char cores[64];
    snprintf(cores, sizeof(cores), "Cores %d of %d ", used_cores(), all_cores_);
    tui_text(w - (int)strlen(cores), 0, cores, (int)strlen(cores), TUI_BLACK, TUI_LIGHTGRAY);
    tui_fill(0, h - 1, w, 1, " ", TUI_BLACK, TUI_CYAN);
    tui_text(1, h - 1, status ? status : "", w - 2, TUI_BLACK, TUI_CYAN);
}

static int hotkey_of(const char *label)
{
    const char *t = label ? strchr(label, '~') : NULL;
    if (!t || !t[1]) return 0;
    int c = (unsigned char)t[1];
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

static void format_seconds(char *buf, size_t len, double secs)
{
    int s = (int)(secs + 0.5);
    if (s >= 3600) snprintf(buf, len, "%d:%02d:%02d", s / 3600, (s / 60) % 60, s % 60);
    else snprintf(buf, len, "%d:%02d", s / 60, s % 60);
}

static double now_seconds(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return tv.tv_sec + tv.tv_usec / 1e6;
}

// Settings dialog ///////////////////////////////////////////////////////////////////////

static void settings_dialog(void)
{
    int value = used_cores();
    int focus = 0; // 0 the cores field, 1 OK, 2 Cancel.
    for (;;)
    {
        draw_desktop("Left/Right or digits change the cores, A uses all, Tab moves, Enter accepts, Esc cancels");
        int w = 48, h = 11;
        int x = (tui_width() - w) / 2, y = (tui_height() - h) / 2;
        tui_window(x, y, w, h, "Settings", TUI_BLACK, TUI_LIGHTGRAY);
        tui_text(x + 3, y + 2, "Cores given to make -j:", 30, TUI_BLACK, TUI_LIGHTGRAY);
        char field[32];
        snprintf(field, sizeof(field), " ◄ %3d ► ", value);
        tui_text(x + 28, y + 2, field, 12, focus == 0 ? TUI_WHITE : TUI_BLACK, focus == 0 ? TUI_BLUE : TUI_CYAN);
        char info[64];
        snprintf(info, sizeof(info), "This machine has %d cores.", all_cores_);
        tui_text(x + 3, y + 4, info, w - 6, TUI_DARKGRAY, TUI_LIGHTGRAY);
        tui_text(x + 3, y + 5, value == all_cores_ ? "(all, also when the machine changes)" : "", w - 6, TUI_DARKGRAY, TUI_LIGHTGRAY);
        int bw = tui_button_width("~O~K") + tui_button_width("~C~ancel") + 4;
        int bx = x + (w - bw) / 2;
        bx += tui_button(bx, y + 7, "~O~K", focus == 1, TUI_LIGHTGRAY) + 4;
        tui_button(bx, y + 7, "~C~ancel", focus == 2, TUI_LIGHTGRAY);
        tui_flush();

        int k = tui_key(-1);
        if (k == TUI_KEY_ESC || k == 'c' || k == 'C' || (k == TUI_KEY_ENTER && focus == 2)) return;
        if (k == 'o' || k == 'O' || (k == TUI_KEY_ENTER && focus != 2))
        {
            cores_ = value == all_cores_ ? 0 : value;
            save_settings();
            return;
        }
        if (k == 9 || k == TUI_KEY_DOWN) focus = (focus + 1) % 3;
        else if (k == TUI_KEY_SHIFT_TAB || k == TUI_KEY_UP) focus = (focus + 2) % 3;
        else if (focus == 0 && k == TUI_KEY_LEFT && value > 1) value--;
        else if (focus == 0 && k == TUI_KEY_RIGHT && value < 4 * all_cores_) value++;
        else if (focus == 0 && (k == 'a' || k == 'A')) value = all_cores_;
        else if (focus == 0 && k >= '0' && k <= '9')
        {
            int v = (value < 100 ? value * 10 : 0) + (k - '0');
            value = v > 0 ? v : 1;
            if (value > 4 * all_cores_) value = k - '0' > 0 ? k - '0' : 1;
        }
        else if (focus == 0 && k == TUI_KEY_BACKSPACE) value = value / 10 > 0 ? value / 10 : 1;
        else if (focus != 0 && (k == TUI_KEY_LEFT || k == TUI_KEY_RIGHT)) focus = focus == 1 ? 2 : 1;
    }
}

// Running a make target /////////////////////////////////////////////////////////////////

#define MAX_LINES 2000
#define LINE_LEN 512

typedef struct
{
    char *lines[MAX_LINES]; // A ring of the last lines of the output.
    int first, count;
    char cur[LINE_LEN];     // The line being read.
    int cur_len;
    int in_escape;          // Skipping an ANSI escape sequence of the output.
} Output;

static void output_push(Output *o)
{
    o->cur[o->cur_len] = 0;
    int idx = (o->first + o->count) % MAX_LINES;
    if (o->count == MAX_LINES)
    {
        free(o->lines[o->first]);
        o->first = (o->first + 1) % MAX_LINES;
        idx = (o->first + o->count - 1) % MAX_LINES;
    }
    else o->count++;
    o->lines[idx] = strdup(o->cur);
    o->cur_len = 0;
}

static void output_add(Output *o, const char *buf, size_t len)
{
    for (size_t i = 0; i < len; i++)
    {
        unsigned char c = (unsigned char)buf[i];
        if (o->in_escape)
        {
            if (o->in_escape == 1) o->in_escape = c == '[' ? 2 : 0;
            else if (c >= 0x40 && c <= 0x7e) o->in_escape = 0;
            continue;
        }
        if (c == 27) o->in_escape = 1;
        else if (c == '\n') output_push(o);
        else if (c == '\r') o->cur_len = 0;
        else if (c == '\t')
        {
            do o->cur[o->cur_len++] = ' '; while (o->cur_len % 8 && o->cur_len < LINE_LEN - 1);
        }
        else if (c >= 32 || c >= 0x80)
        {
            if (o->cur_len < LINE_LEN - 1) o->cur[o->cur_len++] = (char)c;
        }
    }
}

static const char *output_line(Output *o, int i)
{
    if (i < o->count) return o->lines[(o->first + i) % MAX_LINES];
    if (i == o->count && o->cur_len > 0)
    {
        o->cur[o->cur_len] = 0;
        return o->cur;
    }
    return "";
}

static void output_free(Output *o)
{
    for (int i = 0; i < o->count; i++) free(o->lines[(o->first + i) % MAX_LINES]);
    memset(o, 0, sizeof(*o));
}

/** Ask a yes/no question in a small dialog. */
static bool confirm(const char *title, const char *question)
{
    int focus = 1;
    for (;;)
    {
        int w = (int)strlen(question) + 8;
        if (w < 34) w = 34;
        int h = 7;
        int x = (tui_width() - w) / 2, y = (tui_height() - h) / 2;
        tui_window(x, y, w, h, title, TUI_WHITE, TUI_RED);
        tui_text(x + 4, y + 2, question, w - 8, TUI_WHITE, TUI_RED);
        int bw = tui_button_width("~Y~es") + tui_button_width("~N~o") + 4;
        int bx = x + (w - bw) / 2;
        bx += tui_button(bx, y + 4, "~Y~es", focus == 0, TUI_RED) + 4;
        tui_button(bx, y + 4, "~N~o", focus == 1, TUI_RED);
        tui_flush();
        int k = tui_key(-1);
        if (k == 'y' || k == 'Y' || (k == TUI_KEY_ENTER && focus == 0)) return true;
        if (k == 'n' || k == 'N' || k == TUI_KEY_ESC || (k == TUI_KEY_ENTER && focus == 1)) return false;
        if (k == 9 || k == TUI_KEY_LEFT || k == TUI_KEY_RIGHT || k == TUI_KEY_SHIFT_TAB) focus = 1 - focus;
        if (k == TUI_KEY_RESIZE) return false;
    }
}

static void run_target(const MenuItem *item)
{
    char jobs[32];
    snprintf(jobs, sizeof(jobs), "-j%d", used_cores());
    mkdirs(LOG_DIR);
    char log_path[512];
    time_t t0 = time(NULL);
    struct tm tm;
    localtime_r(&t0, &tm);
    snprintf(log_path, sizeof(log_path), LOG_DIR "/%04d%02d%02d-%02d%02d%02d-%s.log", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, item->target);
    FILE *log = fopen(log_path, "w");
    if (log) fprintf(log, "make %s %s\n", jobs, item->target);

    int fds[2];
    if (pipe(fds) != 0) return;
    pid_t pid = fork();
    if (pid == 0)
    {
        // The child gets its own process group, so that Esc can stop make and everything it started.
        setpgid(0, 0);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) dup2(devnull, 0);
        dup2(fds[1], 1);
        dup2(fds[1], 2);
        close(fds[0]);
        close(fds[1]);
        execlp("make", "make", "--no-print-directory", jobs, item->target, (char*)NULL);
        fprintf(stderr, "xmq-i: cannot run make: %s\n", strerror(errno));
        _exit(127);
    }
    setpgid(pid, pid);
    close(fds[1]);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);

    Output out;
    memset(&out, 0, sizeof(out));
    double start = now_seconds(), end = 0;
    bool running = true, cancelled = false;
    int status = 0, scroll = 0; // scroll: lines up from the bottom.
    int frame = 0;
    for (;;)
    {
        if (running)
        {
            char buf[8192];
            ssize_t n;
            while ((n = read(fds[0], buf, sizeof(buf))) > 0)
            {
                output_add(&out, buf, (size_t)n);
                if (log) fwrite(buf, 1, (size_t)n, log);
            }
            if (n == 0 || (n < 0 && errno != EAGAIN && errno != EINTR))
            {
                waitpid(pid, &status, 0);
                if (out.cur_len) output_push(&out);
                running = false;
                end = now_seconds();
                close(fds[0]);
                if (log)
                {
                    fprintf(log, "\nxmq-i: exit %d after %.1f s%s\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1,
                            end - start, cancelled ? " (cancelled)" : "");
                    fclose(log);
                    log = NULL;
                }
            }
        }

        bool ok = !running && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        draw_desktop(running ? "Esc cancels, PgUp/PgDn/Home/End scroll the output"
                             : "Enter closes, PgUp/PgDn/Home/End scroll the output");
        int w = tui_width() - 6, h = tui_height() - 5;
        if (w < 40) w = tui_width();
        if (h < 10) h = tui_height() - 2;
        int x = (tui_width() - w) / 2, y = 2;
        char title[128];
        snprintf(title, sizeof(title), "make %s %s", jobs, item->target);
        int wbg = running ? TUI_BLUE : ok ? TUI_BLUE : TUI_RED;
        tui_window(x, y, w, h, title, TUI_WHITE, wbg);

        char line[256], el[32];
        format_seconds(el, sizeof(el), (running ? now_seconds() : end) - start);
        static const char *spin[] = { "|", "/", "-", "\\" };
        if (running) snprintf(line, sizeof(line), "%s Running  elapsed %s", spin[frame++ / 2 % 4], el);
        else if (cancelled) snprintf(line, sizeof(line), "Cancelled after %s", el);
        else if (ok) snprintf(line, sizeof(line), "Done in %s", el);
        else snprintf(line, sizeof(line), "FAILED (exit %d) after %s", WIFEXITED(status) ? WEXITSTATUS(status) : -1, el);
        tui_text(x + 2, y + 1, line, w - 4, running ? TUI_YELLOW : ok ? TUI_LIGHTGREEN : TUI_YELLOW, wbg);
        char lp[600];
        snprintf(lp, sizeof(lp), "Log %s", log_path);
        int lpl = (int)strlen(lp);
        if (lpl < w - 30) tui_text(x + w - 2 - lpl, y + 1, lp, lpl, TUI_LIGHTGRAY, wbg);
        tui_separator(x, y + 2, w, TUI_WHITE, wbg);

        int rows = h - 4 - (running ? 0 : 3);
        int total = out.count + (out.cur_len > 0 ? 1 : 0);
        if (scroll > total - rows) scroll = total - rows;
        if (scroll < 0) scroll = 0;
        int top = total - rows - scroll;
        if (top < 0) top = 0;
        for (int r = 0; r < rows; r++)
        {
            const char *s = output_line(&out, top + r);
            int fg = TUI_LIGHTGRAY;
            if (strstr(s, "rror") || !strncmp(s, "ERR", 3) || !strncmp(s, "FAIL", 4) || strstr(s, "Fel")) fg = TUI_LIGHTRED;
            else if (strstr(s, "arning")) fg = TUI_YELLOW;
            tui_text(x + 2, y + 3 + r, s, w - 4, fg, wbg);
        }
        if (scroll > 0)
        {
            char more[32];
            snprintf(more, sizeof(more), " ↓ %d more ", scroll);
            tui_text(x + w - 2 - (int)strlen(more), y + h - 1, more, 20, TUI_YELLOW, wbg);
        }
        if (!running) tui_button(x + (w - tui_button_width("~O~K")) / 2, y + h - 3, "~O~K", true, wbg);
        tui_flush();

        int k = tui_key(running ? 100 : -1);
        if (k == TUI_KEY_PGUP) scroll += rows - 1;
        else if (k == TUI_KEY_PGDN) scroll -= rows - 1;
        else if (k == TUI_KEY_UP) scroll++;
        else if (k == TUI_KEY_DOWN) scroll--;
        else if (k == TUI_KEY_HOME) scroll = total;
        else if (k == TUI_KEY_END) scroll = 0;
        else if (running && k == TUI_KEY_ESC)
        {
            if (confirm("Cancel", "Stop the running make?"))
            {
                cancelled = true;
                kill(-pid, SIGTERM);
            }
        }
        else if (!running && (k == TUI_KEY_ENTER || k == TUI_KEY_ESC || k == 'o' || k == 'O')) break;
    }
    output_free(&out);
}

// The main menu /////////////////////////////////////////////////////////////////////////

static int next_item(int i, int dir)
{
    do i = (i + dir + NUM_ITEMS) % NUM_ITEMS; while (!build_menu_[i].label);
    return i;
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1)
    {
        fprintf(stderr, "Usage: xmq-i (started by make i in the source tree)\n");
        return 1;
    }
    if (access("Makefile", R_OK) != 0 || access("tests/i/xmq_i.c", R_OK) != 0)
    {
        fprintf(stderr, "xmq-i: run it in the root of the libxmq source tree (make i).\n");
        return 1;
    }
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    all_cores_ = n > 0 ? (int)n : 1;
    load_settings();
    if (!tui_start())
    {
        fprintf(stderr, "xmq-i: needs a terminal.\n");
        return 1;
    }
    int sel = 1; // Build release.
    for (;;)
    {
        draw_desktop(build_menu_[sel].help);
        int w = 34, h = NUM_ITEMS + 4;
        int x = (tui_width() - w) / 2, y = (tui_height() - h) / 2;
        if (y < 2) y = 2;
        tui_window(x, y, w, h, "Main menu", TUI_BLACK, TUI_LIGHTGRAY);
        for (int i = 0; i < NUM_ITEMS; i++)
        {
            int ry = y + 2 + i;
            if (!build_menu_[i].label)
            {
                tui_separator(x, ry, w, TUI_BLACK, TUI_LIGHTGRAY);
                continue;
            }
            bool s = i == sel;
            int bg = s ? TUI_GREEN : TUI_LIGHTGRAY;
            tui_fill(x + 2, ry, w - 4, 1, " ", TUI_BLACK, bg);
            tui_hot_text(x + 4, ry, build_menu_[i].label, w - 8, s ? TUI_WHITE : TUI_BLACK, s ? TUI_YELLOW : TUI_RED, bg);
        }
        tui_flush();

        int k = tui_key(-1);
        int chosen = -1;
        if (k == TUI_KEY_UP) sel = next_item(sel, -1);
        else if (k == TUI_KEY_DOWN || k == 9) sel = next_item(sel, 1);
        else if (k == TUI_KEY_HOME) sel = next_item(NUM_ITEMS - 1, 1);
        else if (k == TUI_KEY_END) sel = next_item(0, -1);
        else if (k == TUI_KEY_ENTER) chosen = sel;
        else if (k == TUI_KEY_ESC)
        {
            if (confirm("Quit", "Leave xmq-i?")) break;
        }
        else if (k > 0 && k < 128)
        {
            int c = (k >= 'A' && k <= 'Z') ? k + 32 : k;
            for (int i = 0; i < NUM_ITEMS; i++)
            {
                if (build_menu_[i].label && hotkey_of(build_menu_[i].label) == c)
                {
                    sel = i;
                    chosen = i;
                }
            }
        }
        if (chosen < 0) continue;
        const MenuItem *item = &build_menu_[chosen];
        if (item->target) run_target(item);
        else if (hotkey_of(item->label) == 'e') settings_dialog();
        else if (hotkey_of(item->label) == 'q') break;
    }
    tui_stop();
    return 0;
}
