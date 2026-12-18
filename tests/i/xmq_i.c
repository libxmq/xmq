/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/* xmq-i, the test UI started by make i: a main menu (Build, Test, Settings, Quit) whose submenus run the make
   targets of the builds and the tests, captured in a window with the elapsed time and the last lines of the
   output. The number of cores is given to make as -jN and JOBS=N. The full output is saved in build/i/logs/,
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

typedef struct Menu Menu;

typedef enum
{
    ACT_NONE,     // A separator.
    ACT_RUN,      // Run the make target.
    ACT_MENU,     // Open the submenu.
    ACT_CONFIGURE, // Configure the host of the item.
    ACT_SETTINGS,
    ACT_QUIT
} Action;

typedef struct
{
    const char *label;  // The text in the menu, the character between ~ is the hotkey.
    Action action;
    const char *target; // The make target of ACT_RUN.
    const char *help;   // Shown in the status line.
    const char *ask;    // A make variable the user is asked for, with its default, eg "WITHOUT=IXML JSON".
    Menu *sub;          // The submenu of ACT_MENU.
    int host;           // The host of ACT_CONFIGURE.
} MenuItem;

struct Menu
{
    const char *title;
    const MenuItem *items;
    int num;
    int sel, top;    // The selected item and the first visible one.
    int x, y, w, h;  // Placed when it is opened.
};

#define SEP { NULL, ACT_NONE, NULL, NULL, NULL, NULL, 0 }
#define NUM(a) ((int)(sizeof(a) / sizeof(a[0])))

// The Build and Test menus are read from the Makefile: a line
//     #i:<menu>[/<group>][:<target>] [VAR=default] Explanation.
// right before a rule puts its first target (or the named one) in the menu. VAR=default is a make variable the
// user is asked for, eg [WITHOUT=IXML JSON] for test_without. A line
//     #i:groups <menu> <group> <group>...
// gives the order of the groups of a menu, separated by a line with the group name. Within a group the
// targets come in Makefile order; groups that are not listed come last.
static Menu build_menu_ = { "Build", NULL, 0, 0, 0, 0, 0, 0, 0 };
static Menu test_menu_ = { "Test", NULL, 0, 0, 0, 0, 0, 0, 0 };

typedef struct
{
    char *menu, *group, *target, *ask, *help;
    int line;
} Marker;

#define MAX_MARKERS 256
#define MAX_GROUPS 32

typedef struct
{
    Menu *menu;
    const char *name;
    Marker markers[MAX_MARKERS];
    int num;
    char *groups[MAX_GROUPS]; // From #i:groups.
    int num_groups;
} MenuSource;

static MenuSource sources_[2] = { { &build_menu_, "build", { { 0 } }, 0, { 0 }, 0 }, { &test_menu_, "test", { { 0 } }, 0, { 0 }, 0 } };

static MenuSource *source_of(const char *menu)
{
    for (int i = 0; i < 2; i++)
    {
        if (!strcmp(sources_[i].name, menu)) return &sources_[i];
    }
    return NULL;
}

static void menu_append(Menu *m, MenuItem item)
{
    MenuItem *items = (MenuItem*)realloc((void*)m->items, (size_t)(m->num + 1) * sizeof(MenuItem));
    items[m->num] = item;
    m->items = items;
    m->num++;
}

static void menu_add_marker(Menu *m, const Marker *mk)
{
    MenuItem it = { mk->target, ACT_RUN, mk->target, mk->help, mk->ask, NULL, 0 };
    // A target that asks for a variable opens a dialog, which the label shows with ...
    if (mk->ask)
    {
        char *label = (char*)malloc(strlen(mk->target) + 4);
        sprintf(label, "%s...", mk->target);
        it.label = label;
    }
    menu_append(m, it);
}

/** Put the collected targets of a menu in their groups, a separator with the group name between groups. */
static void build_menu(MenuSource *src)
{
    const char *order[MAX_GROUPS + MAX_MARKERS];
    int num = 0;
    for (int i = 0; i < src->num_groups; i++) order[num++] = src->groups[i];
    for (int i = 0; i < src->num; i++)
    {
        const char *g = src->markers[i].group;
        bool seen = false;
        for (int j = 0; j < num && !seen; j++) seen = !strcmp(order[j], g);
        if (!seen) order[num++] = g;
    }
    for (int j = 0; j < num; j++)
    {
        bool first = true;
        for (int i = 0; i < src->num; i++)
        {
            if (strcmp(src->markers[i].group, order[j])) continue;
            if (first && src->menu->num > 0)
            {
                MenuItem sep = { NULL, ACT_NONE, NULL, order[j], NULL, NULL, 0 };
                menu_append(src->menu, sep);
            }
            first = false;
            menu_add_marker(src->menu, &src->markers[i]);
        }
    }
}

/** The first word of a rule line, NULL if the line is not a rule (a recipe, variable, directive or comment). */
static char *rule_target(const char *line)
{
    if (!*line || *line == '\t' || *line == '#' || *line == ' ' || *line == '.') return NULL;
    const char *colon = strchr(line, ':');
    const char *eq = strchr(line, '=');
    if (!colon || colon[1] == '=' || (eq && eq < colon)) return NULL;
    size_t n = strcspn(line, " :");
    char *t = strndup(line, n);
    if (strchr(t, '$'))
    {
        free(t);
        return NULL;
    }
    return t;
}

static void free_marker(Marker *m)
{
    free(m->menu);
    free(m->group);
    free(m->target);
    free(m->ask);
    free(m->help);
}

/** Read the #i: markers of the Makefile into the menus. Problems (a marker not right before a rule, an
    unknown menu) are printed to f, the number of problems is returned. */
static int load_menus(FILE *f)
{
    FILE *mk = fopen("Makefile", "r");
    if (!mk)
    {
        fprintf(f, "Cannot read the Makefile\n");
        return 1;
    }
    Marker pending[8];
    int num_pending = 0, problems = 0, lineno = 0;
    char line[4096];
    while (fgets(line, sizeof(line), mk))
    {
        lineno++;
        line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "#i:groups ", 10))
        {
            char *save = NULL;
            char *menu = strtok_r(line + 10, " ", &save);
            MenuSource *src = menu ? source_of(menu) : NULL;
            if (!src)
            {
                fprintf(f, "Makefile:%d: unknown menu %s, expected build or test\n", lineno, menu ? menu : "");
                problems++;
                continue;
            }
            for (char *g = strtok_r(NULL, " ", &save); g && src->num_groups < MAX_GROUPS; g = strtok_r(NULL, " ", &save))
            {
                src->groups[src->num_groups++] = strdup(g);
            }
            continue;
        }
        if (!strncmp(line, "#i:", 3))
        {
            Marker m;
            memset(&m, 0, sizeof(m));
            m.line = lineno;
            const char *p = line + 3;
            size_t n = strcspn(p, " :/");
            m.menu = strndup(p, n);
            p += n;
            if (*p == '/')
            {
                p++;
                n = strcspn(p, " :");
                m.group = strndup(p, n);
                p += n;
            }
            else m.group = strdup("");
            if (*p == ':')
            {
                p++;
                n = strcspn(p, " ");
                m.target = strndup(p, n);
                p += n;
            }
            while (*p == ' ') p++;
            if (*p == '[')
            {
                const char *end = strchr(p, ']');
                if (end && memchr(p, '=', (size_t)(end - p)))
                {
                    m.ask = strndup(p + 1, (size_t)(end - p - 1));
                    p = end + 1;
                    while (*p == ' ') p++;
                }
            }
            m.help = strdup(p);
            if (num_pending < 8) pending[num_pending++] = m;
            else free_marker(&m);
            continue;
        }
        if (num_pending == 0) continue;
        char *target = rule_target(line);
        for (int i = 0; i < num_pending; i++)
        {
            Marker *m = &pending[i];
            MenuSource *src = source_of(m->menu);
            if (!target)
            {
                fprintf(f, "Makefile:%d: #i: marker not right before a rule\n", m->line);
                problems++;
            }
            else if (!src)
            {
                fprintf(f, "Makefile:%d: unknown menu %s, expected build or test\n", m->line, m->menu);
                problems++;
            }
            else if (src->num < MAX_MARKERS)
            {
                if (!m->target) m->target = strdup(target);
                src->markers[src->num++] = *m;
                continue;
            }
            free_marker(m);
        }
        free(target);
        num_pending = 0;
    }
    fclose(mk);
    for (int i = 0; i < 2; i++)
    {
        MenuSource *src = &sources_[i];
        for (int g = 0; g < src->num_groups; g++)
        {
            bool used = false;
            for (int k = 0; k < src->num && !used; k++) used = !strcmp(src->markers[k].group, src->groups[g]);
            if (!used)
            {
                fprintf(f, "Makefile: #i:groups %s lists %s, which no target uses\n", src->name, src->groups[g]);
                problems++;
            }
        }
        build_menu(src);
    }
    return problems;
}

static Menu config_menu_;
static const char *host_name(int i);

static const MenuItem main_items_[] =
{
    { "~C~onfigure", ACT_MENU, NULL, "The hosts to build for: gcc, filc and cross compilers", NULL, &config_menu_, 0 },
    { "~B~uild", ACT_MENU, NULL, "Build all or parts of xmq", NULL, &build_menu_, 0 },
    { "~T~est", ACT_MENU, NULL, "Run the tests", NULL, &test_menu_, 0 },
    SEP,
    { "~S~ettings...", ACT_SETTINGS, NULL, "The number of cores given to make -j and JOBS", NULL, NULL, 0 },
    { "~Q~uit", ACT_QUIT, NULL, "Leave xmq-i", NULL, NULL, 0 },
};

static Menu main_menu_ = { "Main menu", main_items_, NUM(main_items_), 1, 0, 0, 0, 0, 0 };

// The open menus, the main menu first.
static Menu *stack_[8];
static int depth_ = 0;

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

static void draw_scene(const char *status);

// Settings dialog ///////////////////////////////////////////////////////////////////////

static void settings_dialog(void)
{
    int value = used_cores();
    int focus = 0; // 0 the cores field, 1 OK, 2 Cancel.
    for (;;)
    {
        draw_scene("Left/Right or digits change the cores, A uses all, Tab moves, Enter accepts, Esc cancels");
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

static bool starts_with(const char *s, const char *prefix)
{
    return !strncmp(s, prefix, strlen(prefix));
}

/** The color of an output line, from its form, not from a word anywhere in it: test names like
    error_001_... or ..._error appear in lines that start with OK. */
static int line_color(const char *s)
{
    if (starts_with(s, "OK")) return TUI_LIGHTGREEN;
    if (starts_with(s, "ERR") || starts_with(s, "FAIL") || starts_with(s, "[ERROR]")) return TUI_LIGHTRED;
    // make: *** [Makefile:4: xmq] Error 1 (Fel 1 in Swedish), also make[2]: ***
    if (starts_with(s, "make") && strstr(s, ": ***")) return TUI_LIGHTRED;
    if (strstr(s, ": error:") || strstr(s, ": fatal error:") || strstr(s, "runtime error:") ||
        strstr(s, "ERROR: AddressSanitizer") || strstr(s, "ERROR: LeakSanitizer")) return TUI_LIGHTRED;
    if (strstr(s, ": warning:") || starts_with(s, "[WARNING]")) return TUI_YELLOW;
    return TUI_LIGHTGRAY;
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

/** Run a command captured in a window titled title, its output saved in build/i/logs/<time>-<name>.log.
    Returns the exit code, -1 when it was cancelled or killed. */
static int run_command(const char *name, char *const argv[], const char *title)
{
    mkdirs(LOG_DIR);
    char log_path[512];
    time_t t0 = time(NULL);
    struct tm tm;
    localtime_r(&t0, &tm);
    snprintf(log_path, sizeof(log_path), LOG_DIR "/%04d%02d%02d-%02d%02d%02d-%s.log", tm.tm_year + 1900, tm.tm_mon + 1,
             tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, name);
    FILE *log = fopen(log_path, "w");
    if (log)
    {
        for (int i = 0; argv[i]; i++) fprintf(log, "%s%s", i ? " " : "", argv[i]);
        fprintf(log, "\n");
    }

    int fds[2];
    if (pipe(fds) != 0)
    {
        if (log) fclose(log);
        return -1;
    }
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
        execvp(argv[0], argv);
        fprintf(stderr, "xmq-i: cannot run %s: %s\n", argv[0], strerror(errno));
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
            tui_text(x + 2, y + 3 + r, s, w - 4, line_color(s), wbg);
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
            if (confirm("Cancel", "Stop the running command?"))
            {
                cancelled = true;
                kill(-pid, SIGTERM);
            }
        }
        else if (!running && (k == TUI_KEY_ENTER || k == TUI_KEY_ESC || k == 'o' || k == 'O')) break;
    }
    output_free(&out);
    if (cancelled || !WIFEXITED(status)) return -1;
    return WEXITSTATUS(status);
}

/** Run make -jN JOBS=N target [extra] in the run window. */
static int run_target(const char *target, const char *extra)
{
    char jobs[32], jobs_var[32], title[256];
    snprintf(jobs, sizeof(jobs), "-j%d", used_cores());
    snprintf(jobs_var, sizeof(jobs_var), "JOBS=%d", used_cores());
    snprintf(title, sizeof(title), "make %s %s%s%s", jobs, target, extra ? " " : "", extra ? extra : "");
    char *argv[] = { (char*)"make", (char*)"--no-print-directory", jobs, jobs_var, (char*)target, (char*)extra, NULL };
    return run_command(target, argv, title);
}

// Menus /////////////////////////////////////////////////////////////////////////////////

static int label_cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
    {
        if (*s != '~' && ((unsigned char)*s & 0xc0) != 0x80) n++;
    }
    return n;
}

/** Place a menu: the main menu in the middle, a submenu cascaded below the selected item of its parent. */
static void place_menu(Menu *m, const Menu *parent)
{
    int w = label_cells(m->title) + 8;
    for (int i = 0; i < m->num; i++)
    {
        if (m->items[i].label && label_cells(m->items[i].label) + 10 > w) w = label_cells(m->items[i].label) + 10;
    }
    if (w > tui_width() - 4) w = tui_width() - 4;
    int h = m->num + 4;
    if (h > tui_height() - 4) h = tui_height() - 4;
    if (h < 5) h = 5;
    int x, y;
    if (!parent)
    {
        x = (tui_width() - w) / 2;
        y = (tui_height() - h) / 2;
    }
    else
    {
        x = parent->x + 8;
        y = parent->y + 2 + (parent->sel - parent->top);
    }
    if (x + w + 2 > tui_width()) x = tui_width() - w - 2;
    if (y + h + 2 > tui_height()) y = tui_height() - h - 2;
    if (x < 0) x = 0;
    if (y < 2) y = 2;
    m->x = x;
    m->y = y;
    m->w = w;
    m->h = h;
}

static void draw_menu(Menu *m, bool active)
{
    int rows = m->h - 4;
    if (m->sel < m->top) m->top = m->sel;
    if (m->sel >= m->top + rows) m->top = m->sel - rows + 1;
    if (m->top > m->num - rows) m->top = m->num - rows;
    if (m->top < 0) m->top = 0;
    tui_window(m->x, m->y, m->w, m->h, m->title, TUI_BLACK, TUI_LIGHTGRAY);
    for (int r = 0; r < rows && m->top + r < m->num; r++)
    {
        int i = m->top + r;
        const MenuItem *it = &m->items[i];
        int ry = m->y + 2 + r;
        if (!it->label)
        {
            tui_separator(m->x, ry, m->w, TUI_BLACK, TUI_LIGHTGRAY);
            if (it->help && *it->help)
            {
                char t[64];
                snprintf(t, sizeof(t), " %s ", it->help);
                tui_text(m->x + 3, ry, t, m->w - 6, TUI_BLUE, TUI_LIGHTGRAY);
            }
            continue;
        }
        bool s = i == m->sel;
        int bg = s ? (active ? TUI_GREEN : TUI_CYAN) : TUI_LIGHTGRAY;
        tui_fill(m->x + 2, ry, m->w - 4, 1, " ", TUI_BLACK, bg);
        tui_hot_text(m->x + 4, ry, it->label, m->w - 8, s ? TUI_WHITE : TUI_BLACK, s ? TUI_YELLOW : TUI_RED, bg);
        if (it->action == ACT_MENU) tui_text(m->x + m->w - 4, ry, "►", 1, s ? TUI_WHITE : TUI_BLACK, bg);
    }
    if (m->top > 0) tui_text(m->x + m->w - 4, m->y + 1, "▲", 1, TUI_BLUE, TUI_LIGHTGRAY);
    if (m->top + rows < m->num) tui_text(m->x + m->w - 4, m->y + m->h - 2, "▼", 1, TUI_BLUE, TUI_LIGHTGRAY);
}

/** Word wrap text into lines of at most width cells (ascii widths), returns the number of lines. */
static int wrap(const char *text, int width, char lines[][256], int max_lines)
{
    int n = 0;
    const char *p = text;
    while (*p && n < max_lines)
    {
        while (*p == ' ') p++;
        int len = (int)strlen(p);
        if (len <= width)
        {
            snprintf(lines[n++], 256, "%.255s", p);
            break;
        }
        int cut = width;
        while (cut > 0 && p[cut] != ' ') cut--;
        if (cut == 0) cut = width;
        snprintf(lines[n++], 256, "%.*s", cut, p);
        p += cut;
    }
    return n;
}

/** The Info window next to the active menu: the explanation of the selected target and the make command. */
static void draw_info(const Menu *m)
{
    const MenuItem *it = &m->items[m->sel];
    if ((it->action != ACT_RUN && it->action != ACT_CONFIGURE) || !it->target) return;
    // On the right of the menu, narrower if needed, else on the left.
    int w = 44;
    int x = m->x + m->w + 3;
    int right = tui_width() - x - 2;
    if (right < w) w = right >= 30 ? right : 44;
    if (right < 30)
    {
        x = m->x - w - 3;
        if (x < 0)
        {
            w += x;
            x = 0;
            if (w < 24) return;
        }
    }
    char lines[12][256];
    int n = wrap(it->help ? it->help : "", w - 4, lines, 8);
    char cmd[1100];
    if (it->action == ACT_CONFIGURE) snprintf(cmd, sizeof(cmd), "%s", it->target);
    else snprintf(cmd, sizeof(cmd), "make -j%d JOBS=%d %s%s%s", used_cores(), used_cores(), it->target, it->ask ? " " : "",
                  it->ask ? it->ask : "");
    char cmd_lines[4][256];
    int nc = wrap(cmd, w - 4, cmd_lines, 4);
    int h = n + nc + 5;
    int y = m->y + 2 + (m->sel - m->top) - 2;
    if (y + h + 2 > tui_height()) y = tui_height() - h - 2;
    if (y < 2) y = 2;
    tui_window(x, y, w, h, it->action == ACT_CONFIGURE ? host_name(it->host) : it->target, TUI_WHITE, TUI_CYAN);
    for (int i = 0; i < n; i++) tui_text(x + 2, y + 2 + i, lines[i], w - 4, TUI_BLACK, TUI_CYAN);
    for (int i = 0; i < nc; i++) tui_text(x + 2, y + 3 + n + i, cmd_lines[i], w - 4, TUI_YELLOW, TUI_CYAN);
}

/** The desktop and every open menu, the top one active with its Info window. */
static void draw_scene(const char *status)
{
    draw_desktop(status);
    for (int i = 0; i < depth_; i++) draw_menu(stack_[i], i == depth_ - 1);
    if (depth_ > 0) draw_info(stack_[depth_ - 1]);
}

static int next_item(const Menu *m, int i, int dir)
{
    do i = (i + dir + m->num) % m->num; while (!m->items[i].label);
    return i;
}

/** The letter that selects an item: its hotkey, else the first letter after the test prefix. */
static int key_of(const char *label)
{
    int h = hotkey_of(label);
    if (h) return h;
    const char *p = label;
    if (!strncmp(p, "test", 4)) p += 4;
    if (*p == '_') p++;
    if (!*p) p = label;
    int c = (unsigned char)*p;
    return (c >= 'A' && c <= 'Z') ? c + 32 : c;
}

/** Ask for a line of text. False when cancelled. */
static bool input_dialog(const char *title, const char *prompt, char *buf, size_t size)
{
    size_t len = strlen(buf);
    for (;;)
    {
        draw_scene("Type the value, Enter accepts, Esc cancels");
        int w = 60, h = 8;
        int x = (tui_width() - w) / 2, y = (tui_height() - h) / 2;
        tui_window(x, y, w, h, title, TUI_BLACK, TUI_LIGHTGRAY);
        tui_text(x + 3, y + 2, prompt, w - 6, TUI_BLACK, TUI_LIGHTGRAY);
        tui_fill(x + 3, y + 4, w - 6, 1, " ", TUI_WHITE, TUI_BLUE);
        int max = w - 7;
        const char *shown = len > (size_t)max ? buf + len - max : buf;
        int n = tui_text(x + 3, y + 4, shown, max, TUI_WHITE, TUI_BLUE);
        tui_text(x + 3 + n, y + 4, "_", 1, TUI_YELLOW, TUI_BLUE);
        tui_flush();
        int k = tui_key(-1);
        if (k == TUI_KEY_ESC) return false;
        if (k == TUI_KEY_ENTER) return true;
        if (k == TUI_KEY_BACKSPACE && len > 0) buf[--len] = 0;
        else if (k >= 32 && k < 127 && len + 1 < size)
        {
            buf[len++] = (char)k;
            buf[len] = 0;
        }
    }
}

// Configure ///////////////////////////////////////////////////////////////////////////////

// The hosts the Configure menu offers. Each configured host is a build dir build/<canonical triplet> with a
// spec.mk that make release and make test pick up; a disabled host has its spec.mk renamed to spec.mk.off.
typedef struct
{
    const char *name;    // Shown in the menu.
    const char *tool;    // The compiler that must be found.
    const char *host;    // The --host triplet, NULL for the build machine.
    const char *env;     // Settings before ./configure, eg "CC=emcc LD=emcc STRIP=true".
    const char *install; // How to get the compiler.
    bool filc;           // CC is the found filcc, the build dir gets the vendor filc (see configure.ac).
    char cc[512];        // The found compiler, empty when it is not found.
    char dir[300];       // build/<canonical triplet>
} Host;

static Host hosts_[] =
{
    { "GNU/Linux (gcc)", "gcc", NULL, NULL, "sudo apt install gcc make pkg-config", false, "", "" },
    { "GNU/Linux (filc)", "filcc", NULL, NULL, "Install Fil-C in /opt/fil, see https://fil-c.org/", true, "", "" },
    { "Windows 64 bit (mingw)", "x86_64-w64-mingw32-gcc", "x86_64-w64-mingw32", NULL, "sudo apt install gcc-mingw-w64-x86-64", false, "", "" },
    { "Windows 32 bit (mingw)", "i686-w64-mingw32-gcc", "i686-w64-mingw32", NULL, "sudo apt install gcc-mingw-w64-i686", false, "", "" },
    { "Raspberry Pi 64 bit (aarch64)", "aarch64-linux-gnu-gcc", "aarch64-linux-gnu", NULL, "sudo apt install gcc-aarch64-linux-gnu qemu-user", false, "", "" },
    { "Raspberry Pi 32 bit (armhf)", "arm-linux-gnueabihf-gcc", "arm-linux-gnueabihf", NULL, "sudo apt install gcc-arm-linux-gnueabihf qemu-user", false, "", "" },
    { "WebAssembly (emscripten)", "emcc", "wasm32-unknown-emscripten", "CC=emcc LD=emcc STRIP=true", "sudo apt install emscripten", false, "", "" },
};
#define NUM_HOSTS NUM(hosts_)

static const char *host_name(int i)
{
    return hosts_[i].name;
}

static Menu config_menu_ = { "Configure", NULL, 0, 0, 0, 0, 0, 0, 0 };
static char config_labels_[NUM_HOSTS][128], config_help_[NUM_HOSTS][1024], config_cmd_[NUM_HOSTS][1024];

/** The path of a program found in PATH, false if it is not there. */
static bool find_in_path(const char *prog, char *out, size_t size)
{
    const char *path = getenv("PATH");
    if (!path) return false;
    while (*path)
    {
        size_t n = strcspn(path, ":");
        snprintf(out, size, "%.*s/%s", (int)n, n ? path : ".", prog);
        if (access(out, X_OK) == 0) return true;
        path += n;
        if (*path == ':') path++;
    }
    return false;
}

/** The first line printed by a command, empty if it fails. */
static void first_line_of(const char *cmd, char *out, size_t size)
{
    out[0] = 0;
    FILE *p = popen(cmd, "r");
    if (!p) return;
    if (!fgets(out, (int)size, p)) out[0] = 0;
    out[strcspn(out, "\r\n")] = 0;
    pclose(p);
}

typedef enum { HOST_NOT_FOUND, HOST_NEW, HOST_ON, HOST_OFF } HostState;

static HostState host_state(const Host *h)
{
    char p[400];
    snprintf(p, sizeof(p), "%s/spec.mk", h->dir);
    if (access(p, R_OK) == 0) return HOST_ON;
    snprintf(p, sizeof(p), "%s/spec.mk.off", h->dir);
    if (access(p, R_OK) == 0) return HOST_OFF;
    return h->cc[0] ? HOST_NEW : HOST_NOT_FOUND;
}

/** The CC of a configured host, from its spec.mk or spec.mk.off. */
static void host_configured_cc(const Host *h, char *out, size_t size)
{
    out[0] = 0;
    char p[400];
    snprintf(p, sizeof(p), "%s/spec.mk", h->dir);
    FILE *f = fopen(p, "r");
    if (!f)
    {
        snprintf(p, sizeof(p), "%s/spec.mk.off", h->dir);
        f = fopen(p, "r");
    }
    if (!f) return;
    char line[1024];
    while (fgets(line, sizeof(line), f))
    {
        if (!strncmp(line, "CC:=", 4))
        {
            snprintf(out, size, "%.500s", line + 4);
            out[strcspn(out, "\r\n")] = 0;
            break;
        }
    }
    fclose(f);
}

/** Find the compilers and the build dirs of the hosts (once), and (again after every change) the menu. */
static void refresh_hosts(bool find)
{
    if (find)
    {
        char native[256];
        first_line_of("sh autoconf/config.guess 2>/dev/null", native, sizeof(native));
        for (int i = 0; i < NUM_HOSTS; i++)
        {
            Host *h = &hosts_[i];
            h->cc[0] = 0;
            if (h->filc && access("/opt/fil/bin/filcc", X_OK) == 0) snprintf(h->cc, sizeof(h->cc), "/opt/fil/bin/filcc");
            else if (!find_in_path(h->tool, h->cc, sizeof(h->cc))) h->cc[0] = 0;
            char canonical[256] = "";
            if (h->host)
            {
                char cmd[300];
                snprintf(cmd, sizeof(cmd), "sh autoconf/config.sub %s 2>/dev/null", h->host);
                first_line_of(cmd, canonical, sizeof(canonical));
            }
            else snprintf(canonical, sizeof(canonical), "%s", native);
            if (h->filc)
            {
                // cpu-vendor-os becomes cpu-filc-os, as configure.ac names it.
                char *v = strchr(canonical, '-');
                char *o = v ? strchr(v + 1, '-') : NULL;
                if (o)
                {
                    char tmp[256];
                    snprintf(tmp, sizeof(tmp), "%.*s-filc%s", (int)(v - canonical), canonical, o);
                    snprintf(canonical, sizeof(canonical), "%s", tmp);
                }
            }
            snprintf(h->dir, sizeof(h->dir), "build/%s", canonical[0] ? canonical : "unknown");
        }
    }
    MenuItem *items = (MenuItem*)realloc((void*)config_menu_.items, NUM_HOSTS * sizeof(MenuItem));
    for (int i = 0; i < NUM_HOSTS; i++)
    {
        Host *h = &hosts_[i];
        HostState st = host_state(h);
        static const char *marks[] = { "      ", "[   ] ", "[on ] ", "[off] " };
        snprintf(config_labels_[i], sizeof(config_labels_[i]), "%s%s%s", marks[st], h->name, st == HOST_NOT_FOUND ? " -" : "");
        char cc[512];
        host_configured_cc(h, cc, sizeof(cc));
        switch (st)
        {
        case HOST_NOT_FOUND:
            snprintf(config_help_[i], sizeof(config_help_[i]), "%s was not found. %s", h->filc ? "/opt/fil/bin/filcc or filcc in PATH" : h->tool, h->install);
            break;
        case HOST_NEW:
            snprintf(config_help_[i], sizeof(config_help_[i]), "Not configured. Enter configures %s with %s.", h->dir, h->cc);
            break;
        case HOST_ON:
            snprintf(config_help_[i], sizeof(config_help_[i]), "On: make release builds %s (CC %s)%s.", h->dir, cc[0] ? cc : "?",
                     strstr(h->dir, "-w64-mingw32") ? ", make test skips the windows builds" : " and make test tests it");
            break;
        case HOST_OFF:
            snprintf(config_help_[i], sizeof(config_help_[i]), "Off: %s (CC %s) is kept but not built.", h->dir, cc[0] ? cc : "?");
            break;
        }
        snprintf(config_cmd_[i], sizeof(config_cmd_[i]), "%s%s%s%s./configure%s%s", h->filc ? "CC=" : "", h->filc ? (h->cc[0] ? h->cc : "filcc") : "",
                 h->filc ? " " : "", h->env ? h->env : "", h->env ? " " : "", h->host ? " --host=" : "");
        if (h->host) strncat(config_cmd_[i], h->host, sizeof(config_cmd_[i]) - strlen(config_cmd_[i]) - 1);
        MenuItem it = { config_labels_[i], ACT_CONFIGURE, config_cmd_[i], config_help_[i], NULL, NULL, i };
        items[i] = it;
    }
    config_menu_.items = items;
    config_menu_.num = NUM_HOSTS;
}

/** A dialog with a text and a row of buttons, returns the chosen button or -1 for Esc. */
static int choice_dialog(const char *title, const char *text, const char **buttons, int num)
{
    int focus = 0;
    for (;;)
    {
        draw_scene("Left/Right or Tab choose, Enter accepts, Esc cancels");
        int bw = 0;
        for (int i = 0; i < num; i++) bw += tui_button_width(buttons[i]) + 3;
        int w = bw + 6 > 60 ? bw + 6 : 60;
        char lines[8][256];
        int n = wrap(text, w - 6, lines, 8);
        int h = n + 7;
        int x = (tui_width() - w) / 2, y = (tui_height() - h) / 2;
        tui_window(x, y, w, h, title, TUI_BLACK, TUI_LIGHTGRAY);
        for (int i = 0; i < n; i++) tui_text(x + 3, y + 2 + i, lines[i], w - 6, TUI_BLACK, TUI_LIGHTGRAY);
        int bx = x + (w - bw + 3) / 2;
        for (int i = 0; i < num; i++) bx += tui_button(bx, y + h - 3, buttons[i], i == focus, TUI_LIGHTGRAY) + 3;
        tui_flush();
        int k = tui_key(-1);
        if (k == TUI_KEY_ESC) return -1;
        if (k == TUI_KEY_ENTER) return focus;
        if (k == 9 || k == TUI_KEY_RIGHT) focus = (focus + 1) % num;
        else if (k == TUI_KEY_SHIFT_TAB || k == TUI_KEY_LEFT) focus = (focus + num - 1) % num;
        else if (k > 0 && k < 128)
        {
            int c = (k >= 'A' && k <= 'Z') ? k + 32 : k;
            for (int i = 0; i < num; i++)
            {
                if (hotkey_of(buttons[i]) == c) return i;
            }
        }
    }
}

/** Run configure for a host. Configure points build/default at the new build; for any other host than the
    gcc build of this machine the link is put back, so that build/default stays the native build. */
static void configure_host(int i)
{
    Host *h = &hosts_[i];
    char old_default[512] = "";
    ssize_t n = readlink("build/default", old_default, sizeof(old_default) - 1);
    old_default[n > 0 ? n : 0] = 0;
    char *argv[16];
    int argc = 0;
    char cc[600], host[300], env[256];
    argv[argc++] = (char*)"env";
    if (h->filc)
    {
        snprintf(cc, sizeof(cc), "CC=%s", h->cc);
        argv[argc++] = cc;
    }
    if (h->env)
    {
        snprintf(env, sizeof(env), "%s", h->env);
        char *save = NULL;
        for (char *t = strtok_r(env, " ", &save); t && argc < 12; t = strtok_r(NULL, " ", &save)) argv[argc++] = t;
    }
    argv[argc++] = (char*)"./configure";
    if (h->host)
    {
        snprintf(host, sizeof(host), "--host=%s", h->host);
        argv[argc++] = host;
    }
    argv[argc] = NULL;
    char title[1100];
    snprintf(title, sizeof(title), "%s", config_cmd_[i]);
    char name[300];
    snprintf(name, sizeof(name), "configure-%s", h->dir + 6);
    run_command(name, argv, title);
    bool native_gcc = !h->host && !h->filc;
    if (!native_gcc && old_default[0])
    {
        unlink("build/default");
        if (symlink(old_default, "build/default") != 0) { /* configure made a new link, keep it. */ }
    }
    refresh_hosts(false);
}

static void host_dialog(int i)
{
    Host *h = &hosts_[i];
    HostState st = host_state(h);
    char text[1600];
    if (st == HOST_NOT_FOUND)
    {
        snprintf(text, sizeof(text), "%s", config_help_[i]);
        const char *b[] = { "~O~K" };
        choice_dialog(h->name, text, b, 1);
        return;
    }
    if (st == HOST_NEW)
    {
        snprintf(text, sizeof(text), "Configure a build for %s in %s: %s", h->name, h->dir, config_cmd_[i]);
        const char *b[] = { "~C~onfigure", "Cancel" };
        if (choice_dialog(h->name, text, b, 2) == 0) configure_host(i);
        return;
    }
    char spec[400], off[400];
    snprintf(spec, sizeof(spec), "%s/spec.mk", h->dir);
    snprintf(off, sizeof(off), "%s/spec.mk.off", h->dir);
    if (st == HOST_ON)
    {
        snprintf(text, sizeof(text), "%s Off keeps the build dir but make release and make test skip it. "
                 "Reconfigure runs: %s", config_help_[i], config_cmd_[i]);
        const char *b[] = { "O~f~f", "~R~econfigure", "Cancel" };
        int c = choice_dialog(h->name, text, b, 3);
        if (c == 0) rename(spec, off);
        else if (c == 1) configure_host(i);
    }
    else
    {
        snprintf(text, sizeof(text), "%s On builds and tests it again. Reconfigure runs: %s", config_help_[i], config_cmd_[i]);
        const char *b[] = { "O~n~", "~R~econfigure", "Cancel" };
        int c = choice_dialog(h->name, text, b, 3);
        if (c == 0) rename(off, spec);
        else if (c == 1)
        {
            // Configure writes a new spec.mk; the old disabled one would come back on the next On.
            unlink(off);
            configure_host(i);
        }
    }
    refresh_hosts(false);
}

static void choose(Menu *m, int i)
{
    const MenuItem *it = &m->items[i];
    m->sel = i;
    if (it->action == ACT_MENU && it->sub->num == 0) return;
    if (it->action == ACT_MENU)
    {
        place_menu(it->sub, m);
        stack_[depth_++] = it->sub;
    }
    else if (it->action == ACT_RUN)
    {
        char extra[256] = "";
        if (it->ask)
        {
            const char *eq = strchr(it->ask, '=');
            char name[64], value[192], prompt[128];
            snprintf(name, sizeof(name), "%.*s", (int)(eq - it->ask), it->ask);
            snprintf(value, sizeof(value), "%s", eq + 1);
            snprintf(prompt, sizeof(prompt), "make %s %s=", it->target, name);
            if (!input_dialog(it->target, prompt, value, sizeof(value))) return;
            snprintf(extra, sizeof(extra), "%s=%s", name, value);
        }
        run_target(it->target, extra[0] ? extra : NULL);
    }
    else if (it->action == ACT_CONFIGURE) host_dialog(it->host);
    else if (it->action == ACT_SETTINGS) settings_dialog();
}

int main(int argc, char **argv)
{
    bool list = argc == 2 && !strcmp(argv[1], "--list");
    if (argc > 2 || (argc == 2 && !list))
    {
        fprintf(stderr, "Usage: xmq-i [--list] (started by make i in the source tree)\n"
                "--list prints the menus read from the #i: markers of the Makefile, and fails on a bad marker.\n");
        return 1;
    }
    if (access("Makefile", R_OK) != 0 || access("tests/i/xmq_i.c", R_OK) != 0)
    {
        fprintf(stderr, "xmq-i: run it in the root of the libxmq source tree (make i).\n");
        return 1;
    }
    int problems = load_menus(stderr);
    refresh_hosts(true);
    if (list)
    {
        Menu *menus[] = { &build_menu_, &test_menu_ };
        for (int k = 0; k < 2; k++)
        {
            for (int i = 0; i < menus[k]->num; i++)
            {
                const MenuItem *it = &menus[k]->items[i];
                if (!it->label)
                {
                    printf("%-5s -- %s\n", k ? "test" : "build", it->help);
                    continue;
                }
                printf("%-5s %-32s %s%s%s%s\n", k ? "test" : "build", it->target, it->ask ? "[" : "", it->ask ? it->ask : "",
                       it->ask ? "] " : "", it->help);
            }
        }
        return problems ? 1 : 0;
    }
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    all_cores_ = n > 0 ? (int)n : 1;
    load_settings();
    if (!tui_start())
    {
        fprintf(stderr, "xmq-i: needs a terminal.\n");
        return 1;
    }
    stack_[depth_++] = &main_menu_;
    place_menu(&main_menu_, NULL);
    for (;;)
    {
        Menu *m = stack_[depth_ - 1];
        draw_scene(m->items[m->sel].help);
        tui_flush();

        int k = tui_key(-1);
        if (k == TUI_KEY_RESIZE)
        {
            for (int i = 0; i < depth_; i++) place_menu(stack_[i], i ? stack_[i - 1] : NULL);
        }
        else if (k == TUI_KEY_UP) m->sel = next_item(m, m->sel, -1);
        else if (k == TUI_KEY_DOWN || k == 9) m->sel = next_item(m, m->sel, 1);
        else if (k == TUI_KEY_HOME) m->sel = next_item(m, m->num - 1, 1);
        else if (k == TUI_KEY_END) m->sel = next_item(m, 0, -1);
        else if (k == TUI_KEY_PGUP || k == TUI_KEY_PGDN)
        {
            for (int i = 0; i < m->h - 5; i++)
            {
                int s = next_item(m, m->sel, k == TUI_KEY_PGUP ? -1 : 1);
                if ((k == TUI_KEY_PGUP) != (s < m->sel)) break;
                m->sel = s;
            }
        }
        else if (k == TUI_KEY_ENTER || (k == TUI_KEY_RIGHT && m->items[m->sel].action == ACT_MENU))
        {
            if (m->items[m->sel].action == ACT_QUIT) break;
            choose(m, m->sel);
        }
        else if (k == TUI_KEY_ESC || k == TUI_KEY_LEFT)
        {
            if (depth_ > 1) depth_--;
            else if (k == TUI_KEY_ESC && confirm("Quit", "Leave xmq-i?")) break;
        }
        else if (k > 0 && k < 128)
        {
            // A hotkey chooses its item; a letter shared by several items moves to the next of them.
            int c = (k >= 'A' && k <= 'Z') ? k + 32 : k;
            int found = -1, count = 0;
            for (int j = 1; j <= m->num; j++)
            {
                int i = (m->sel + j) % m->num;
                if (m->items[i].label && key_of(m->items[i].label) == c)
                {
                    if (found < 0) found = i;
                    count++;
                }
            }
            if (found < 0) continue;
            if (count == 1 && hotkey_of(m->items[found].label))
            {
                if (m->items[found].action == ACT_QUIT) break;
                choose(m, found);
            }
            else m->sel = found;
        }
    }
    tui_stop();
    return 0;
}
