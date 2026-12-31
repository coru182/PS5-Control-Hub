/* SPDX-License-Identifier: GPL-3.0-or-later
 * PS5 Control Hub firmware probe (issue #12): does every function Control Hub
 * imports exist on this firmware? Imports nothing itself (no libc, no libkernel
 * stubs): it only uses the SDK start-up code, so if this shows no notification at
 * all, the SDK start-up itself fails on this firmware.
 * Result: a PS5 notification and /data/ps5-control-hub-fwprobe.txt.
 */
#include <stdint.h>
#include <stddef.h>
#include "probe_syms.h"

uint32_t kernel_get_fw_version(void);
unsigned long kernel_dynlib_dlsym(int pid, unsigned int handle, const char *sym);
void *__dlopen(const char *filename, int flags);
void *__dlsym(void *handle, const char *symbol);

typedef struct { char _unk[45]; char message[3075]; } NotifyRequest;
static int (*p_notify)(int, NotifyRequest *, size_t, int);
static int (*p_open)(const char *, int, ...);
static long (*p_write)(int, const void *, size_t);
static int (*p_close)(int);
static int (*p_mkdir)(const char *, int);

static char g_out[16384];
static size_t g_n;
static NotifyRequest g_req;

static void put(const char *s) { while (*s && g_n + 1 < sizeof(g_out)) g_out[g_n++] = *s++; g_out[g_n] = 0; }
static void put_hex(uint32_t v) {
    char b[11] = "0x";
    for (int i = 0; i < 8; ++i) b[2 + i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
    b[10] = 0;
    put(b);
}
static void put_dec(unsigned v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v); put(b + i); }
static int streq(const char *a, const char *b) { while (*a && *a == *b) { ++a; ++b; } return *a == *b; }

static void *ksym(const char *name) {
    void *p = (void *)kernel_dynlib_dlsym(-1, 0x1, name);
    if (!p) p = (void *)kernel_dynlib_dlsym(-1, 0x2001, name);
    return p;
}

static void notify(const char *msg) {
    if (!p_notify) return;
    for (size_t i = 0; i < sizeof(g_req); ++i) ((char *)&g_req)[i] = 0;
    size_t i = 0;
    while (msg[i] && i + 1 < sizeof(g_req.message)) { g_req.message[i] = msg[i]; ++i; }
    p_notify(0, &g_req, sizeof(g_req), 0);
}

int main(void) {
    p_notify = (int (*)(int, NotifyRequest *, size_t, int))ksym("sceKernelSendNotificationRequest");
    p_open = (int (*)(const char *, int, ...))ksym("open");
    p_write = (long (*)(int, const void *, size_t))ksym("write");
    p_close = (int (*)(int))ksym("close");
    p_mkdir = (int (*)(const char *, int))ksym("mkdir");
    notify("Control Hub fwprobe: running / ejecutando");

    put("PS5 Control Hub fwprobe v0.29.1\nfirmware: ");
    put_hex(kernel_get_fw_version());
    put("\nkernel helpers: notify="); put(p_notify ? "ok" : "MISSING");
    put(" open="); put(p_open ? "ok" : "MISSING");
    put(" write="); put(p_write ? "ok" : "MISSING");
    put("\n");

    unsigned total = 0, missing = 0, libs_bad = 0;
    const char *cur = "";
    void *h = 0;
    char first_missing[96] = "";
    for (size_t i = 0; i < sizeof(k_libs) / sizeof(k_libs[0]); ++i) {
        if (!streq(cur, k_libs[i][0])) {
            cur = k_libs[i][0];
            h = __dlopen(cur, 2 /* RTLD_NOW: 0 is refused with EINVAL */);
            put("lib "); put(cur); put(h ? ": loaded\n" : ": CAN'T LOAD\n");
            if (!h) ++libs_bad;
        }
        ++total;
        void *p = h ? __dlsym(h, k_libs[i][1]) : 0;
        if (!p) {
            ++missing;
            put("  MISSING "); put(k_libs[i][1]); put("\n");
            if (!first_missing[0]) {
                size_t k = 0;
                for (const char *s = k_libs[i][1]; *s && k + 1 < sizeof(first_missing); ++s) first_missing[k++] = *s;
                first_missing[k] = 0;
            }
        }
    }
    put("result: "); put_dec(total - missing); put("/"); put_dec(total); put(" functions found, ");
    put_dec(libs_bad); put(" libraries failed\n");

    if (p_open && p_write && p_close) {
        int fd = p_open("/data/ps5-control-hub-fwprobe.txt", 0x0601 /* O_WRONLY|O_CREAT|O_TRUNC */, 0666);
        if (fd >= 0) { p_write(fd, g_out, g_n); p_close(fd); }
    }
    char msg[256];
    size_t n = 0;
    const char *a = missing ? "Control Hub fwprobe: MISSING " : "Control Hub fwprobe: all OK / todo OK ";
    while (*a) msg[n++] = *a++;
    if (missing) {
        for (const char *s = first_missing; *s && n < 200; ++s) msg[n++] = *s;
        a = " (+ see /data/ps5-control-hub-fwprobe.txt)";
        while (*a && n < 250) msg[n++] = *a++;
    } else {
        a = "(/data/ps5-control-hub-fwprobe.txt)";
        while (*a && n < 250) msg[n++] = *a++;
    }
    msg[n] = 0;
    notify(msg);
    return 0;
}

/* no libc: the compiler may still emit these */
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
