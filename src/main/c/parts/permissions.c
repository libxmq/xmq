/* libxmq - Copyright (C) 2026 Fredrik Öhrström (spdx: MIT) */

#ifndef BUILDING_DIST_XMQ

#include"always.h"
#include"permissions.h"
#include<limits.h>
#include<stdlib.h>
#include<string.h>
#include<sys/stat.h>
#include<unistd.h>

#endif

#ifdef PERMISSIONS_MODULE

/** A list of strings. */
typedef struct
{
    char **s;
    size_t n;
} PermNames;

struct XMQPermissions
{
    PermNames reading, writing;  // Directories.
    PermNames env_vars;
    PermNames named;             // The files named by the user,
    PermNames included;          // and those that were included.
    char *source;
    char *loader_prefix;
    bool refused;
};

static bool perm_add(PermNames *names, const char *s)
{
    char **more = (char**)realloc(names->s, (names->n + 1) * sizeof(char*));
    if (!more) return false;
    names->s = more;
    char *copy = strdup(s);
    if (!copy) return false;
    names->s[names->n++] = copy;
    return true;
}

static void perm_free_names(PermNames *names)
{
    for (size_t i = 0; i < names->n; i++) free(names->s[i]);
    free(names->s);
    names->s = NULL;
    names->n = 0;
}

/** The real path of something that exists, without links and .., NULL when it does not exist. */
static char *perm_real_path(const char *path)
{
#ifdef PLATFORM_WINAPI
    // Links are not followed here.
    struct stat st;
    if (stat(path, &st)) return NULL;
    char *p = _fullpath(NULL, path, 0);
    for (char *q = p; q && *q; q++) if (*q == '\\') *q = '/';
    return p;
#else
    return realpath(path, NULL);
#endif
}

static bool perm_is_separator(char c)
{
#ifdef PLATFORM_WINAPI
    if (c == '\\') return true;
#endif
    return c == '/';
}

/** The path without links and .., also of something that does not exist: then it is the real path
    of the directory above that exists and the names below it. NULL when that is not possible. */
static char *perm_resolve(const char *path)
{
    if (!path || !*path) return NULL;
    char *real = perm_real_path(path);
    if (real) return real;
#ifndef PLATFORM_WINAPI
    // It exists, but not what it leads to: a link to a file that a write would make somewhere else.
    struct stat st;
    if (!lstat(path, &st)) return NULL;
#endif
    size_t n = strlen(path);
    while (n > 1 && perm_is_separator(path[n - 1])) n--;
    size_t start = n;
    while (start > 0 && !perm_is_separator(path[start - 1])) start--;
    size_t len = n - start;
    const char *name = path + start;
    if (!len || (len == 2 && name[0] == '.' && name[1] == '.')) return NULL;
    char *above = start ? strndup(path, start) : strdup(".");
    char *dir = above && strlen(above) < n ? perm_resolve(above) : NULL;
    if (!start && above && !dir) dir = perm_resolve(above);
    free(above);
    if (!dir) return NULL;
    if (len == 1 && name[0] == '.') return dir;
    size_t d = strlen(dir);
    if (d && dir[d - 1] == '/') d--;
    char *all = (char*)malloc(d + len + 2);
    if (all)
    {
        memcpy(all, dir, d);
        all[d] = '/';
        memcpy(all + d + 1, name, len);
        all[d + 1 + len] = 0;
    }
    free(dir);
    return all;
}

static bool perm_same(const char *a, const char *b, size_t n)
{
#ifdef PLATFORM_WINAPI
    return !strncasecmp(a, b, n);
#else
    return !strncmp(a, b, n);
#endif
}

/** Whether the resolved file is the directory, or in or below it. */
static bool perm_is_below(const char *file, const char *directory)
{
    char *dir = perm_resolve(directory);
    if (!dir) return false;
    size_t n = strlen(dir);
    while (n > 0 && dir[n - 1] == '/') n--;
    bool below = perm_same(file, dir, n) && (file[n] == '/' || file[n] == 0);
    free(dir);
    return below;
}

static bool perm_is_below_any(const char *file, const PermNames *directories)
{
    for (size_t i = 0; i < directories->n; i++) if (perm_is_below(file, directories->s[i])) return true;
    return false;
}

/** Whether the resolved file is the other file. */
static bool perm_is_file(const char *file, const char *other)
{
    char *o = other ? perm_resolve(other) : NULL;
    bool same = o && strlen(o) == strlen(file) && perm_same(o, file, strlen(o));
    free(o);
    return same;
}

/** Whether the resolved file is in the same directory as the named file. */
static bool perm_is_beside(const char *file, const char *named)
{
    // Stdin, a pipe of the shell or a file descriptor has no directory of its own.
    if (!strncmp(named, "/dev/", 5) || !strncmp(named, "/proc/", 6)) return false;
    size_t n = strlen(named);
    while (n > 0 && !perm_is_separator(named[n - 1])) n--;
    char *above = n ? strndup(named, n) : strdup(".");
    char *dir = above ? perm_resolve(above) : NULL;
    free(above);
    if (!dir) return false;
    size_t d = strlen(dir);
    while (d > 0 && dir[d - 1] == '/') d--;
    bool beside = perm_same(file, dir, d) && file[d] == '/' && !strchr(file + d + 1, '/');
    free(dir);
    return beside;
}

/** The path of the url of a document, NULL when it is not a file. To be freed. */
static char *perm_url_file(const char *url)
{
    if (!url || !*url || !strcmp(url, "-")) return NULL;
    if (strncmp(url, "file:", 5)) return strdup(url);
    url += 5;
    if (!strncmp(url, "//localhost/", 12)) url += 11;
    else if (!strncmp(url, "//", 2)) url += 2;
#ifdef PLATFORM_WINAPI
    if (url[0] == '/' && url[1] && url[2] == ':') url++;
#endif
    // The %XX escapes become bytes.
    char *file = strdup(url), *to = file;
    for (const char *p = url; file && *p; p++)
    {
        char hex[3] = { p[0] == '%' ? p[1] : (char)0, 0, 0 };
        if (hex[0]) hex[1] = p[2];
        char *end = NULL;
        long c = hex[0] && hex[1] ? strtol(hex, &end, 16) : 0;
        if (c > 0 && end == hex + 2)
        {
            *to++ = (char)c;
            p += 2;
        }
        else *to++ = *p;
    }
    if (file) *to = 0;
    return file;
}

XMQStatus xmqNewPermissions(XMQPermissions **permissions)
{
    if (!permissions) return XMQ_ERROR_BAD_VALUE;
    *permissions = (XMQPermissions*)calloc(1, sizeof(XMQPermissions));
    return *permissions ? XMQ_OK : XMQ_ERROR_OOM;
}

void xmqFreePermissions(XMQPermissions *p)
{
    if (!p) return;
    perm_free_names(&p->reading);
    perm_free_names(&p->writing);
    perm_free_names(&p->env_vars);
    perm_free_names(&p->named);
    perm_free_names(&p->included);
    free(p->source);
    free(p->loader_prefix);
    free(p);
}

XMQStatus xmqPermitReading(XMQPermissions *p, const char *dir)
{
    if (!p || !dir || !*dir) return XMQ_ERROR_BAD_VALUE;
    return perm_add(&p->reading, dir) ? XMQ_OK : XMQ_ERROR_OOM;
}

XMQStatus xmqPermitWriting(XMQPermissions *p, const char *dir)
{
    if (!p || !dir || !*dir) return XMQ_ERROR_BAD_VALUE;
    return perm_add(&p->writing, dir) ? XMQ_OK : XMQ_ERROR_OOM;
}

XMQStatus xmqPermitEnvVar(XMQPermissions *p, const char *name)
{
    if (!p || !name || !*name) return XMQ_ERROR_BAD_VALUE;
    return perm_add(&p->env_vars, name) ? XMQ_OK : XMQ_ERROR_OOM;
}

static bool perm_copy_names(PermNames *to, const PermNames *from)
{
    for (size_t i = 0; i < from->n; i++) if (!perm_add(to, from->s[i])) return false;
    return true;
}

XMQPermissions *xmq_permissions_copy(const XMQPermissions *p)
{
    XMQPermissions *c = NULL;
    if (xmqNewPermissions(&c) != XMQ_OK) return NULL;
    if (!p) return c;
    bool ok = perm_copy_names(&c->reading, &p->reading) && perm_copy_names(&c->writing, &p->writing) &&
        perm_copy_names(&c->env_vars, &p->env_vars) && perm_copy_names(&c->named, &p->named);
    if (ok && p->loader_prefix) ok = (c->loader_prefix = strdup(p->loader_prefix)) != NULL;
    if (ok) return c;
    xmqFreePermissions(c);
    return NULL;
}

void xmq_permissions_add_named(XMQPermissions *p, const char *url)
{
    char *file = p ? perm_url_file(url) : NULL;
    if (file) perm_add(&p->named, file);
    free(file);
}

void xmq_permissions_set_source(XMQPermissions *p, const char *url)
{
    if (!p) return;
    free(p->source);
    p->source = perm_url_file(url);
}

void xmq_permissions_set_loader_prefix(XMQPermissions *p, const char *prefix)
{
    free(p->loader_prefix);
    p->loader_prefix = strdup(prefix);
}

bool xmq_permissions_uses_loader(const XMQPermissions *p, const char *uri)
{
    return !p || !p->loader_prefix || !strncmp(uri, p->loader_prefix, strlen(p->loader_prefix));
}

bool xmq_permits_reading(XMQPermissions *p, XmqReadKind kind, const char *file)
{
    if (!p) return true;
    char *real = perm_resolve(file);
    bool ok = false;
    if (real)
    {
        ok = perm_is_below_any(real, &p->reading) || perm_is_file(real, p->source);
        for (size_t i = 0; i < p->named.n && !ok; i++) ok = perm_is_file(real, p->named.s[i]);
        for (size_t i = 0; i < p->included.n && !ok; i++) ok = perm_is_file(real, p->included.s[i]);
        for (size_t i = 0; i < p->named.n && !ok && kind == XMQ_READ_INCLUDE; i++)
        {
            // An included file can be read again, document('') in it reads the file itself.
            ok = perm_is_beside(real, p->named.s[i]) && perm_add(&p->included, real);
        }
    }
    free(real);
    if (!ok) p->refused = true;
    return ok;
}

bool xmq_permits_writing(XMQPermissions *p, const char *file, const char *output_dir)
{
    if (!p) return true;
    char *real = perm_resolve(file);
    char *dir = perm_url_file(output_dir);
    bool ok = real && (perm_is_below_any(real, &p->writing) || (dir && perm_is_below(real, dir)));
    free(dir);
    free(real);
    if (!ok) p->refused = true;
    return ok;
}

bool xmq_permits_env_var(const XMQPermissions *p, const char *name)
{
    if (!p) return true;
    for (size_t i = 0; i < p->env_vars.n; i++) if (!strcmp(p->env_vars.s[i], name)) return true;
    return false;
}

bool xmq_permissions_take_refused(XMQPermissions *p)
{
    bool refused = p && p->refused;
    if (p) p->refused = false;
    return refused;
}

#endif // PERMISSIONS_MODULE
