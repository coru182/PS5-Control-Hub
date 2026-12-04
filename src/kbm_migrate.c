/*
 * PS5 Control Hub — one-time copy of the settings folder (see kbm_migrate.h).
 */
#include "kbm_migrate.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }

/* 1 = copied, 0 = already there (left alone), -1 = error (a half-written copy is removed) */
static int copy_file(const char *src, const char *dst) {
    int in = open(src, O_RDONLY);
    if (in < 0) return -1;
    int out = open(dst, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (out < 0) { int e = errno; close(in); return e == EEXIST ? 0 : -1; }
    char buf[4096];
    ssize_t r;
    int rc = 1;
    while (rc > 0 && (r = read(in, buf, sizeof(buf))) != 0) {
        if (r < 0) { rc = -1; break; }
        for (ssize_t off = 0; off < r; ) {
            ssize_t w = write(out, buf + off, (size_t)(r - off));
            if (w <= 0) { rc = -1; break; }
            off += w;
        }
    }
    close(in);
    if (close(out) != 0) rc = -1;
    if (rc < 0) unlink(dst);
    return rc;
}

/* The regular files of one folder (no sub-folders). */
static int copy_files(const char *src, const char *dst, int *errors) {
    DIR *d = opendir(src);
    if (!d) return 0;
    if (!is_dir(dst) && mkdir(dst, 0755) != 0 && errno != EEXIST) { closedir(d); ++*errors; return 0; }
    int copied = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || strcmp(e->d_name, "launch.ini") == 0) continue;
        char s[512], t[512];
        if (snprintf(s, sizeof(s), "%s/%s", src, e->d_name) >= (int)sizeof(s)) continue;
        if (snprintf(t, sizeof(t), "%s/%s", dst, e->d_name) >= (int)sizeof(t)) continue;
        struct stat st;
        if (stat(s, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        int rc = copy_file(s, t);
        if (rc > 0) ++copied;
        else if (rc < 0) ++*errors;
    }
    closedir(d);
    return copied;
}

int kbm_migrate_settings(const char *old_dir, const char *new_dir, char *msg, size_t n) {
    if (msg && n) msg[0] = 0;
    if (!old_dir || !new_dir || !is_dir(old_dir) || is_dir(new_dir)) return 0;
    if (mkdir(new_dir, 0755) != 0 && errno != EEXIST) {
        if (msg && n) snprintf(msg, n, "settings: could not create %s (errno %d); still using defaults", new_dir, errno);
        return -1;
    }
    int errors = 0;
    int copied = copy_files(old_dir, new_dir, &errors);
    char so[512], sn[512];
    if (snprintf(so, sizeof(so), "%s/profiles", old_dir) < (int)sizeof(so) &&
        snprintf(sn, sizeof(sn), "%s/profiles", new_dir) < (int)sizeof(sn) && is_dir(so))
        copied += copy_files(so, sn, &errors);
    if (msg && n)
        snprintf(msg, n, "settings copied from %s to %s: %d file(s)%s", old_dir, new_dir, copied,
                 errors ? ", some could not be copied" : "");
    return copied;
}
