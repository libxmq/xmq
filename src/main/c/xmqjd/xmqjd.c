/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

/*
  xmqjd, the xmq java daemon: run xmqj without starting java each time. It is used through xmqj:

    export XMQ_JAVA_DAEMON=$(build/xmqj --start-daemon)
    build/xmqj doc.xmq :to-xml
    build/xmqj --stop-daemon

  xmqj --start-daemon --max-idle=30s (or 5m or 1h) sets how long it waits for the next command before
  it exits by itself, the default is 60 seconds. If XMQ_JAVA_DAEMON is already set and that daemon
  works, then no other is started and the same address is printed.

  With XMQ_JAVA_DAEMON set, xmqj executes this program, which sends the command line to the daemon,
  a java that is already running (org.libxmq.imp.Daemon). XMQ_JAVA_DAEMON is unix:/path/to/socket.
  When the daemon cannot be reached, or runs in another directory, then xmqj is started as usual.

  A request is the bytes XMQJ1, R (run), P (ping, is it
  working) or S (stop), a byte with 1 if stdout is a terminal, for P
  and R the string current directory, and for R the number of environment variables, these, the
  number of arguments, these. A number is 4 bytes, big endian. A string is its length and its bytes.

  The daemon answers with frames: a byte, a length and that many bytes.
    O and E   write the bytes to stdout or stderr
    I         read stdin, the client sends a string, which is empty at the end of the file.
              Nothing is read from stdin unless the command wants it, like without a daemon.
    X         the length is the exit code, the last frame
    F         the daemon cannot run this, start xmqj
*/

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

/* The longest time to wait for java to start. */
#define START_SECONDS 60

static void fail(const char *msg, const char *arg)
{
    fprintf(stderr, "xmqjd: %s%s\n", msg, arg);
    exit(1);
}

static bool write_all(int fd, const void *data, size_t len)
{
    const char *p = (const char*)data;
    while (len > 0)
    {
        ssize_t n = write(fd, p, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
}

static bool read_all(int fd, void *data, size_t len)
{
    char *p = (char*)data;
    while (len > 0)
    {
        ssize_t n = read(fd, p, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        p += n;
        len -= (size_t)n;
    }
    return true;
}

/* The request is collected here and sent with one write. */
static char *request_;
static size_t request_len_, request_cap_;

static void add(const void *data, size_t len)
{
    if (request_len_ + len > request_cap_)
    {
        request_cap_ = (request_len_ + len) * 2;
        request_ = (char*)realloc(request_, request_cap_);
        if (!request_) fail("out of memory", "");
    }
    memcpy(request_ + request_len_, data, len);
    request_len_ += len;
}

static void put_number(unsigned char *b, uint32_t v)
{
    b[0] = (unsigned char)(v >> 24);
    b[1] = (unsigned char)(v >> 16);
    b[2] = (unsigned char)(v >> 8);
    b[3] = (unsigned char)v;
}

static void add_number(uint32_t v)
{
    unsigned char b[4];
    put_number(b, v);
    add(b, 4);
}

static void add_string(const char *s)
{
    size_t len = strlen(s);
    add_number((uint32_t)len);
    add(s, len);
}

static uint32_t number(const unsigned char *b)
{
    return ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
}

/* Connect to unix:/path, returns -1 if there is no daemon. */
static int connect_daemon(const char *address)
{
    struct sockaddr_un sa;
    if (strncmp(address, "unix:", 5)) fail("XMQ_JAVA_DAEMON should be unix:/path but is ", address);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    if (strlen(address + 5) >= sizeof(sa.sun_path)) fail("too long path in ", address);
    strcpy(sa.sun_path, address + 5);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (connect(fd, (struct sockaddr*)&sa, sizeof(sa)) != 0)
    {
        close(fd);
        return -1;
    }
    return fd;
}

/* Does the daemon work, and does it run in this directory. Then it answers X, within some seconds. */
static bool ping_daemon(const char *address)
{
    char cwd[4096];
    unsigned char head[5];
    struct timeval tv = { 5, 0 };
    if (!getcwd(cwd, sizeof(cwd))) return false;
    int fd = connect_daemon(address);
    if (fd < 0) return false;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    request_len_ = 0;
    add("XMQJ1P", 7); /* The terminating zero is the flags. */
    add_string(cwd);
    bool ok = write_all(fd, request_, request_len_) && read_all(fd, head, 5) && head[0] == 'X';
    close(fd);
    return ok;
}

/* Start java as usual, there is no daemon that can do it. */
static void run_xmqj(const char *program, char **argv)
{
    unsetenv("XMQ_JAVA_DAEMON");
    signal(SIGPIPE, SIG_DFL);
    argv[0] = (char*)program;
    execv(program, argv);
    fail("cannot run ", program);
}

/* The seconds of 30s, 5m or 1h. */
static long idle_seconds(const char *s)
{
    char *end;
    long n;
    errno = 0;
    n = strtol(s, &end, 10);
    long unit = !strcmp(end, "s") ? 1 : !strcmp(end, "m") ? 60 : !strcmp(end, "h") ? 3600 : 0;
    /* At most a year. */
    if (s[0] < '0' || s[0] > '9' || errno || !unit || n < 1 || n > 366L * 24 * 3600 / unit)
    {
        fail("--max-idle should be a time like 30s, 5m or 1h but is ", s);
    }
    return n * unit;
}

static void start_daemon(const char *program, long idle)
{
    char max_idle[64];
    const char *tmp = getenv("TMPDIR");
    char dir[4096], path[4200], address[4300], log[4200], arg[4300];
    if (!tmp || !tmp[0] || strlen(tmp) > 60) tmp = "/tmp";
    /* Only the user can enter the directory, so only the user can use the daemon. */
    snprintf(dir, sizeof(dir), "%s/xmqjd-XXXXXX", tmp);
    if (!mkdtemp(dir)) fail("cannot create ", dir);
    snprintf(path, sizeof(path), "%s/socket", dir);
    snprintf(log, sizeof(log), "%s/log", dir);
    snprintf(address, sizeof(address), "unix:%s", path);
    snprintf(arg, sizeof(arg), "--run-daemon=%s", path);

    snprintf(max_idle, sizeof(max_idle), "--max-idle=%ld", idle);

    pid_t pid = fork();
    if (pid < 0) fail("cannot fork", "");
    if (pid == 0)
    {
        /* The daemon must not keep any file of the caller open, $(xmqj --start-daemon) would wait for it. */
        setsid();
        int in = open("/dev/null", O_RDONLY);
        int out = open(log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        dup2(in, 0);
        dup2(out, 1);
        dup2(out, 2);
        for (int fd = 3; fd < 1024; fd++) close(fd);
        unsetenv("XMQ_JAVA_DAEMON");
        execl(program, program, arg, max_idle, (char*)NULL);
        _exit(127);
    }
    for (int i = 0; i < START_SECONDS * 100; i++)
    {
        int status;
        if (ping_daemon(address))
        {
            printf("%s\n", address);
            return;
        }
        if (waitpid(pid, &status, WNOHANG) == pid) fail("the daemon did not start, see ", log);
        struct timespec ts = { 0, 10 * 1000 * 1000 };
        nanosleep(&ts, NULL);
    }
    kill(-pid, SIGTERM);
    fail("the daemon did not answer, see ", log);
}

static void stop_daemon(const char *address)
{
    char c;
    if (!address || !address[0]) fail("XMQ_JAVA_DAEMON is not set", "");
    int fd = connect_daemon(address);
    /* It has already exited, it does so when it is not used. */
    if (fd < 0) return;
    write_all(fd, "XMQJ1S", 7); /* The terminating zero is the flags. */
    /* It closes the connection when it exits. */
    while (read_all(fd, &c, 1)) { }
    close(fd);
}

int main(int argc, char **argv)
{
    const char *address = getenv("XMQ_JAVA_DAEMON");
    const char *program = getenv("XMQJD_PROGRAM");
    char *saved;
    if (!program) fail("run xmqj --start-daemon, xmqj uses this program", "");
    saved = strdup(program);
    if (!saved) fail("out of memory", "");
    program = saved;
    unsetenv("XMQJD_PROGRAM");
    /* Like in java, a closed pipe is not a reason to stop. */
    signal(SIGPIPE, SIG_IGN);

    if (argc > 1 && !strcmp(argv[1], "--start-daemon"))
    {
        long idle = 60;
        if (argc == 3 && !strncmp(argv[2], "--max-idle=", 11)) idle = idle_seconds(argv[2] + 11);
        else if (argc != 2) fail("usage: xmqj --start-daemon [--max-idle=30s|5m|1h]", "");
        if (address && address[0] && ping_daemon(address)) printf("%s\n", address);
        else start_daemon(program, idle);
        return 0;
    }
    if (argc > 1 && !strcmp(argv[1], "--stop-daemon"))
    {
        if (argc != 2) fail("usage: xmqj --stop-daemon", "");
        stop_daemon(address);
        return 0;
    }

    char cwd[4096];
    /* The language server talks for a long time, it gets its own java. */
    if (!address || (argc == 2 && !strcmp(argv[1], "lsp")) || !getcwd(cwd, sizeof(cwd))) run_xmqj(program, argv);
    int fd = connect_daemon(address);
    if (fd < 0) run_xmqj(program, argv);

    uint32_t num_env = 0;
    while (environ[num_env]) num_env++;
    add("XMQJ1R", 6);
    add(isatty(1) ? "\1" : "\0", 1);
    add_string(cwd);
    add_number(num_env);
    for (uint32_t i = 0; i < num_env; i++) add_string(environ[i]);
    add_number((uint32_t)(argc - 1));
    for (int i = 1; i < argc; i++) add_string(argv[i]);
    if (!write_all(fd, request_, request_len_)) run_xmqj(program, argv);

    static char buf[65536];
    unsigned char head[5];
    while (read_all(fd, head, 5))
    {
        uint32_t len = number(head + 1);
        switch (head[0])
        {
        case 'O':
        case 'E':
            while (len > 0)
            {
                size_t n = len < sizeof(buf) ? len : sizeof(buf);
                if (!read_all(fd, buf, n)) fail("lost the connection to the daemon", "");
                write_all(head[0] == 'O' ? 1 : 2, buf, n);
                len -= (uint32_t)n;
            }
            break;
        case 'I':
        {
            ssize_t n;
            unsigned char b[4];
            do n = read(0, buf, sizeof(buf)); while (n < 0 && errno == EINTR);
            if (n < 0) n = 0;
            put_number(b, (uint32_t)n);
            if (!write_all(fd, b, 4) || !write_all(fd, buf, (size_t)n)) fail("lost the connection to the daemon", "");
            break;
        }
        case 'X':
            return (int)(len & 255);
        case 'F':
            close(fd);
            run_xmqj(program, argv);
            break;
        default:
            fail("unknown answer from the daemon", "");
        }
    }
    fail("lost the connection to the daemon", "");
    return 1;
}
