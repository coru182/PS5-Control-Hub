/* SPDX-License-Identifier: GPL-3.0-or-later
 * GTA VI (PPSA38500 v01.002.001): 1:1 raw mouse aim and live vehicle detection.
 *
 * Reverse engineering, hook site, code cave and in-vehicle flag: soldsawn
 * (https://github.com/soldsawn/ps5-gta6-rawaim). The cave source is in
 * tools/gta6/cave.s. proc_cr3 / phys_rw follow VI-Patch (ZiZc3).
 *
 * What this file writes into the game, and only after checking each spot:
 *   - 13 bytes at the camLookAroundHelper::Update hook site (must be the
 *     original instructions, or our own jump from an earlier run)
 *   - 184 bytes of code cave in .text padding (must be all zero, or our cave)
 *   - 48 bytes of state in .bss (must be all zero, or carry our magic)
 * If any spot holds something else (VI-Patch "No clothing" uses the same
 * padding, for one) raw aim stays off and only the read-only vehicle
 * detection runs. Different game version = nothing is read or written.
 */
#include "kbm_gta6.h"
#include "kbm_engine.h"

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define GTA6_MAX_CLASSES 32

typedef struct { uint32_t vt; int layer; } Gta6Class;

static pthread_mutex_t g_lock6 = PTHREAD_MUTEX_INITIALIZER;
static Gta6Class g_classes[GTA6_MAX_CLASSES];
static int g_n_classes = 0, g_classes_dirty = 0;

static int learned_locked(uint32_t vt) {
    for (int i = 0; i < g_n_classes; ++i) if (g_classes[i].vt == vt) return g_classes[i].layer;
    return -1;
}

void gta6_learn_layer(uint32_t vt, int layer) {
    if (!vt || layer < KBM_LAYER_FOOT || layer > KBM_LAYER_AIR || layer == KBM_LAYER_BOTH) return;
    pthread_mutex_lock(&g_lock6);
    int i = 0;
    while (i < g_n_classes && g_classes[i].vt != vt) ++i;
    if (i == g_n_classes) {
        if (g_n_classes == GTA6_MAX_CLASSES) i = GTA6_MAX_CLASSES - 1;   /* full: replace the last one */
        else ++g_n_classes;
        g_classes[i].vt = vt;
        g_classes[i].layer = -1;
    }
    if (g_classes[i].layer != layer) { g_classes[i].layer = layer; g_classes_dirty = 1; }
    pthread_mutex_unlock(&g_lock6);
}

static const char *layer_word(int l) {
    return l == KBM_LAYER_BIKE ? "bike" : l == KBM_LAYER_AIR ? "air" : l == KBM_LAYER_FOOT ? "foot" : "car";
}

void gta6_load_learned(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[96];
    pthread_mutex_lock(&g_lock6);
    g_n_classes = 0;
    while (fgets(line, sizeof(line), f) && g_n_classes < GTA6_MAX_CLASSES) {
        unsigned vt = 0; char w[16] = {0};
        if (line[0] == '#' || sscanf(line, "%x %15s", &vt, w) != 2 || !vt) continue;
        int l = !strcmp(w, "bike") ? KBM_LAYER_BIKE : !strcmp(w, "air") ? KBM_LAYER_AIR :
                !strcmp(w, "car") ? KBM_LAYER_VEHICLE : !strcmp(w, "foot") ? KBM_LAYER_FOOT : -1;
        if (l < 0) continue;
        g_classes[g_n_classes].vt = vt;
        g_classes[g_n_classes].layer = l;
        ++g_n_classes;
    }
    g_classes_dirty = 0;
    pthread_mutex_unlock(&g_lock6);
    fclose(f);
}

void gta6_save_learned_if_dirty(const char *path) {
    pthread_mutex_lock(&g_lock6);
    if (!g_classes_dirty) { pthread_mutex_unlock(&g_lock6); return; }
    char tmp[256];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "# GTA VI vehicle classes (vtable RVA, v01.002.001) -> mode. Learned when you press the\n"
                   "# vehicle-mode key inside a vehicle. Delete this file to forget them.\n");
        for (int i = 0; i < g_n_classes; ++i) fprintf(f, "%08x %s\n", g_classes[i].vt, layer_word(g_classes[i].layer));
        if (fclose(f) == 0 && rename(tmp, path) == 0) g_classes_dirty = 0;
    }
    pthread_mutex_unlock(&g_lock6);
}

const char *gta6_state_name(int st) {
    switch (st) {
    case GTA6_ST_WAITING: return "waiting";
    case GTA6_ST_UNSUPPORTED: return "unsupported";
    case GTA6_ST_BLOCKED: return "blocked";
    case GTA6_ST_DETECT: return "detect";
    case GTA6_ST_ATTACHED: return "attached";
    case GTA6_ST_ACTIVE: return "active";
    default: return "off";
    }
}

#if defined(__PROSPERO__) && !KBM_DIAG_ONLY
/* ======================================================================= PS5 */
#include <sys/sysctl.h>
#include <sys/types.h>
#include <sys/user.h>
#include <unistd.h>
#include <ps5/kernel.h>

extern void ghostpad_status_log(const char *fmt, ...);
#define RLOG(...) ghostpad_status_log("[GTA6] " __VA_ARGS__)

int sceKernelGetAppInfo(pid_t pid, void *info);

#define HOOK_RVA      0x04b97483ull
#define HOOK_LEN      13
#define CAVE_RVA      0x08f6a000ull
#define STATE_RVA     0x0e7c2100ull
#define CAMTIME_RVA   0x0e799610ull
#define CAM_DIR_RVA   0x0adb8a30ull
#define DIR_INVEH     0x0c1cull     /* u8: 1 = the gameplay camera follows a vehicle */
#define DIR_VEHICLE   0x0298ull     /* CVehicle* */
#define RELRO_LO      0x09ecc000ull /* .data.rel.ro: where the vtables live */
#define RELRO_HI      0x0a3f0000ull
#define RAW_MAGIC     0x52415736u   /* 'RAW6' */
#define SENS_SCALE    0.00035       /* radians per count per sensitivity step */
#define VEH_HOLD_NS   2500000000ull /* hold look-around 2.5 s after the mouse moves (GTA V PC follow cam) */

typedef struct {
    uint32_t magic, enabled;          /* enabled: 0 sync only, 1 active, 2 active + hold look-around */
    float total_yaw, total_pitch;     /* producer (us), cumulative radians */
    float last_yaw, last_pitch;       /* consumer (cave) */
    uint32_t frame_hits, reset_req, last_reset, last_time;
    float frame_dyaw, frame_dpitch;
} RawAimState;

static const uint8_t ORIG_BYTES[HOOK_LEN] = {
    0xc5, 0xf8, 0x10, 0x43, 0x30, 0xc5, 0xf8, 0x59, 0x03, 0xc5, 0xf8, 0x11, 0x03
};
/* tools/gta6/cave.s assembled at 0x8f6a000 (state 0xe7c2100, camtime 0xe799610, ret 0x4b97490). */
static const uint8_t CAVE_BYTES[184] = {
    0xc5, 0xf8, 0x10, 0x43, 0x30, 0xc5, 0xf8, 0x59, 0x03, 0xc5, 0xf8, 0x11,
    0x03, 0x50, 0x48, 0x8d, 0x05, 0xeb, 0x80, 0x85, 0x05, 0xff, 0x40, 0x18,
    0x81, 0x38, 0x36, 0x57, 0x41, 0x52, 0x0f, 0x85, 0x8e, 0x00, 0x00, 0x00,
    0x83, 0x78, 0x04, 0x00, 0x74, 0x22, 0x51, 0x8b, 0x48, 0x1c, 0x3b, 0x48,
    0x20, 0x74, 0x2e, 0x89, 0x48, 0x20, 0xc5, 0xfa, 0x7e, 0x40, 0x08, 0xc5,
    0xf9, 0xd6, 0x40, 0x10, 0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf9, 0xd6, 0x40,
    0x28, 0x59, 0xeb, 0x66, 0xc5, 0xfa, 0x7e, 0x40, 0x08, 0xc5, 0xf9, 0xd6,
    0x40, 0x10, 0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf9, 0xd6, 0x40, 0x28, 0xeb,
    0x51, 0x8b, 0x0d, 0xa9, 0xf5, 0x82, 0x05, 0x3b, 0x48, 0x24, 0x74, 0x1d,
    0x89, 0x48, 0x24, 0xc5, 0xfa, 0x7e, 0x40, 0x08, 0xc5, 0xfa, 0x7e, 0x48,
    0x10, 0xc5, 0xf8, 0x5c, 0xd1, 0xc5, 0xf9, 0xd6, 0x40, 0x10, 0xc5, 0xf9,
    0xd6, 0x50, 0x28, 0xeb, 0x05, 0xc5, 0xfa, 0x7e, 0x50, 0x28, 0xc5, 0xf8,
    0x10, 0x03, 0xc5, 0xf8, 0x58, 0xc2, 0xc5, 0xf8, 0x11, 0x03, 0x83, 0x78,
    0x04, 0x02, 0x74, 0x07, 0xc4, 0xe2, 0x79, 0x17, 0xd2, 0x74, 0x0a, 0xc7,
    0x83, 0xc0, 0x03, 0x00, 0x00, 0x00, 0x00, 0x80, 0x3f, 0x59, 0x58, 0xe9,
    0xd8, 0xd3, 0xc2, 0xfb
};

static int g_state = GTA6_ST_OFF;
static pid_t g_pid = -1, g_bad_pid = -1;   /* g_bad_pid: version mismatch, don't retry this process */
static uint64_t g_base, g_dmap, g_cr3, g_state_pa;
static int g_hooked;                       /* our jump + cave are in this process */
static int g_hooks_allowed = 1;
static uint32_t g_enabled_val;
static int g_hook_live, g_in_vehicle = -1;
static uint32_t g_vclass;
static uint64_t g_veh;                     /* CVehicle* while in a vehicle with a known class, else 0 */
static uint64_t g_last_try_ns, g_last_poll_ns, g_last_call_ns, g_last_cave_ns, g_hit_change_ns, g_last_mouse_ns;
static uint32_t g_last_hits, g_reset_seq;
static double g_acc_yaw, g_acc_pitch;

static uint64_t mono(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static int title_of(pid_t pid, char out[16]) {
    uint8_t info[0x100];
    memset(info, 0, sizeof(info));
    if (sceKernelGetAppInfo(pid, info)) return -1;
    for (size_t i = 0; i + 9 <= sizeof(info); i++) {
        size_t k;
        for (k = 0; k < 9; k++) {
            uint8_t c = info[i + k];
            if (k < 4 ? (c < 'A' || c > 'Z') : (c < '0' || c > '9')) break;
        }
        if (k == 9) { memcpy(out, info + i, 9); out[9] = '\0'; return 0; }
    }
    return -1;
}

static pid_t find_gta(void) {
    int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC, 0 };
    size_t sz = 0;
    if (sysctl(mib, 4, NULL, &sz, NULL, 0) || !sz) return -1;
    sz += sz / 4;
    uint8_t *buf = malloc(sz);
    if (!buf) return -1;
    if (sysctl(mib, 4, buf, &sz, NULL, 0)) { free(buf); return -1; }
    pid_t found = -1;
    char tid[16];
    for (uint8_t *p = buf; p < buf + sz;) {
        struct kinfo_proc *ki = (struct kinfo_proc *)p;
        if (ki->ki_structsize <= 0) break;
        p += ki->ki_structsize;
        if (ki->ki_pid <= 0 || strncmp(ki->ki_comm, "eboot.bin", 9)) continue;
        if (!title_of(ki->ki_pid, tid) && !strcmp(tid, GTA6_TITLE_ID)) { found = ki->ki_pid; break; }
    }
    free(buf);
    return found;
}

static uint64_t proc_cr3(pid_t pid, uint64_t *dmap) {
    intptr_t proc = kernel_get_proc(pid);
    if (!proc || !KERNEL_OFFSET_VMSPACE_VM_PMAP) return 0;
    uint64_t vms = (uint64_t)kernel_getlong(proc + KERNEL_OFFSET_PROC_P_VMSPACE);
    uint64_t d[2];
    if (!vms || kernel_copyout((intptr_t)(vms + KERNEL_OFFSET_VMSPACE_VM_PMAP + 32), d, sizeof(d))) return 0;
    if (dmap) *dmap = d[0] - d[1];
    return d[1];
}

/* Same process, same address space: guards every write against a game that closed
 * (its page tables would be freed and reused). */
static int alive(void) {
    return g_pid > 0 && proc_cr3(g_pid, NULL) == g_cr3;
}

static uint64_t v2p(uint64_t va, uint64_t *lim) {
    uint64_t e = g_cr3 & 0x000ffffffffff000ull;
    for (int sh = 39; sh >= 12; sh -= 9) {
        e = (uint64_t)kernel_getlong((intptr_t)(g_dmap + e + ((va >> sh) & 0x1ff) * 8));
        if (!(e & 1)) return (uint64_t)-1;
        if ((e & 0x80) || sh == 12) {
            e &= (1ull << 52) - (1ull << sh);
            e |= va & ((1ull << sh) - 1);
            if (lim) *lim = (e | ((1ull << sh) - 1)) + 1;
            return e;
        }
        e &= 0x000ffffffffff000ull;
    }
    return (uint64_t)-1;
}

static int phys_rw(uint64_t va, void *buf, size_t len, int wr) {
    uint8_t *p = buf;
    while (len) {
        uint64_t lim = 0, pa = v2p(va, &lim);
        if (pa == (uint64_t)-1) return -1;
        size_t c = (size_t)(lim - pa);
        if (c > len) c = len;
        int r = wr ? kernel_copyin(p, (intptr_t)(g_dmap + pa), c) : kernel_copyout((intptr_t)(g_dmap + pa), p, c);
        if (r) return -1;
        va += c; p += c; len -= c;
    }
    return 0;
}

/* State fields: one cached physical address (48 bytes, one page), one kernel call per access. */
static int state_rw(size_t off, void *buf, size_t len, int wr) {
    if (!g_state_pa) return -1;
    intptr_t a = (intptr_t)(g_dmap + g_state_pa + off);
    return wr ? kernel_copyin(buf, a, len) : kernel_copyout(a, buf, len);
}

static int all_zero(const uint8_t *b, size_t n) {
    for (size_t i = 0; i < n; ++i) if (b[i]) return 0;
    return 1;
}

static void build_jump(uint8_t out[HOOK_LEN]) {
    int32_t rel = (int32_t)((int64_t)CAVE_RVA - ((int64_t)HOOK_RVA + 5));
    out[0] = 0xe9;
    memcpy(out + 1, &rel, 4);
    memset(out + 5, 0x90, HOOK_LEN - 5);
}

static void detach_locked(const char *why) {
    if (g_pid > 0) RLOG("detached (%s)\n", why);
    g_pid = -1; g_base = g_cr3 = g_state_pa = 0;
    g_hooked = 0; g_enabled_val = 0; g_hook_live = 0;
    g_in_vehicle = -1; g_vclass = 0; g_veh = 0; g_last_mouse_ns = 0;
    g_state = GTA6_ST_WAITING;
}

static void set_enabled_locked(uint32_t en) {
    if (!g_hooked || g_enabled_val == en) return;
    if (!en && !alive()) { detach_locked("game closed"); return; }   /* the game may be gone: write nothing */
    if (state_rw(0x04, &en, 4, 1) == 0) g_enabled_val = en;
}

static void bump_reset_locked(void) {
    if (!g_hooked) return;
    ++g_reset_seq;
    state_rw(0x1c, &g_reset_seq, 4, 1);
}

/* Install the hook. Every spot is read and checked first. Returns the new state. */
static int try_hook_locked(void) {
    uint8_t cur[HOOK_LEN], jump[HOOK_LEN], cave[sizeof(CAVE_BYTES)];
    RawAimState st;
    build_jump(jump);
    if (phys_rw(g_base + HOOK_RVA, cur, HOOK_LEN, 0) ||
        phys_rw(g_base + CAVE_RVA, cave, sizeof(cave), 0) ||
        phys_rw(g_base + STATE_RVA, &st, sizeof(st), 0)) return GTA6_ST_BLOCKED;
    int ours = !memcmp(cur, jump, HOOK_LEN);
    int cave_ok = all_zero(cave, sizeof(cave)) || !memcmp(cave, CAVE_BYTES, sizeof(cave));
    int state_ok = all_zero((const uint8_t *)&st, sizeof(st)) || st.magic == RAW_MAGIC;
    if (ours && memcmp(cave, CAVE_BYTES, sizeof(cave))) {
        RLOG("our jump is there but the cave at +0x%llx was overwritten by another patch: leaving it alone\n",
             (unsigned long long)CAVE_RVA);
        return GTA6_ST_BLOCKED;
    }
    if (!cave_ok || !state_ok) {
        RLOG("raw aim OFF: %s at +0x%llx is used by another patch (VI-Patch \"No clothing\" uses this space). "
             "Vehicle detection still works\n", !cave_ok ? "code space" : "state memory",
             (unsigned long long)(!cave_ok ? CAVE_RVA : STATE_RVA));
        return GTA6_ST_BLOCKED;
    }
    memset(&st, 0, sizeof(st));
    st.magic = RAW_MAGIC;
    st.reset_req = g_reset_seq = 1;
    g_acc_yaw = g_acc_pitch = 0.0;
    uint8_t chk[sizeof(CAVE_BYTES)];
    if (phys_rw(g_base + STATE_RVA, &st, sizeof(st), 1) ||
        phys_rw(g_base + CAVE_RVA, (void *)CAVE_BYTES, sizeof(CAVE_BYTES), 1) ||
        phys_rw(g_base + CAVE_RVA, chk, sizeof(chk), 0) || memcmp(chk, CAVE_BYTES, sizeof(chk))) {
        RLOG("could not write the cave/state: raw aim off\n");
        return GTA6_ST_BLOCKED;
    }
    if (!ours && (phys_rw(g_base + HOOK_RVA, jump, HOOK_LEN, 1) ||
                  phys_rw(g_base + HOOK_RVA, cur, HOOK_LEN, 0) || memcmp(cur, jump, HOOK_LEN))) {
        RLOG("could not write the hook: raw aim off\n");
        return GTA6_ST_BLOCKED;
    }
    uint64_t lim = 0;
    uint64_t pa = v2p(g_base + STATE_RVA, &lim);
    if (pa == (uint64_t)-1 || lim - pa < sizeof(RawAimState)) return GTA6_ST_BLOCKED;
    g_state_pa = pa;
    g_hooked = 1;
    g_enabled_val = 0;
    g_last_hits = 0;
    g_hit_change_ns = 0;
    RLOG("raw aim hook %s (cave +0x%llx, state +0x%llx)\n", ours ? "found from an earlier run" : "installed",
         (unsigned long long)CAVE_RVA, (unsigned long long)STATE_RVA);
    return GTA6_ST_ATTACHED;
}

static void try_attach_locked(void) {
    pid_t pid = find_gta();
    if (pid <= 0) return;
    if (pid == g_bad_pid) { g_state = GTA6_ST_UNSUPPORTED; return; }
    uint32_t h = 0;
    if (kernel_dynlib_handle(pid, "eboot.bin", &h)) return;
    intptr_t b = kernel_dynlib_mapbase_addr(pid, h);
    if (b <= 0) return;
    uint64_t dmap = 0, cr3 = proc_cr3(pid, &dmap);
    if (!cr3) {
        RLOG("no page-table access on this firmware: GTA VI extras off\n");
        g_bad_pid = pid;
        g_state = GTA6_ST_UNSUPPORTED;
        return;
    }
    g_pid = pid; g_base = (uint64_t)b; g_cr3 = cr3; g_dmap = dmap;
    /* Version check, read only: the hook site holds the original bytes or our jump. */
    uint8_t cur[HOOK_LEN], jump[HOOK_LEN];
    build_jump(jump);
    if (phys_rw(g_base + HOOK_RVA, cur, HOOK_LEN, 0) ||
        (memcmp(cur, ORIG_BYTES, HOOK_LEN) && memcmp(cur, jump, HOOK_LEN))) {
        RLOG("pid %d: camera code doesn't match v01.002.001 (other game version, or another mod hooks the "
             "camera): GTA VI extras off, nothing written\n", (int)pid);
        g_bad_pid = pid;
        g_pid = -1;
        g_state = GTA6_ST_UNSUPPORTED;
        return;
    }
    RLOG("GTA VI pid %d base 0x%llx (v01.002.001)\n", (int)pid, (unsigned long long)g_base);
    g_state = g_hooks_allowed ? try_hook_locked() : GTA6_ST_DETECT;
}

static void read_vehicle_locked(void) {
    uint64_t dir = 0, veh = 0, vt = 0;
    uint8_t inveh = 0;
    if (phys_rw(g_base + CAM_DIR_RVA, &dir, 8, 0) || dir < 0x400000ull || (dir & 7) ||
        phys_rw(dir + DIR_INVEH, &inveh, 1, 0)) {
        g_in_vehicle = -1; g_vclass = 0; g_veh = 0;
        return;
    }
    int now_in = inveh ? 1 : 0;
    uint32_t cls = 0;
    if (now_in && !phys_rw(dir + DIR_VEHICLE, &veh, 8, 0) && veh >= 0x400000ull && !(veh & 7) &&
        !phys_rw(veh, &vt, 8, 0) && vt >= g_base + RELRO_LO && vt < g_base + RELRO_HI)
        cls = (uint32_t)(vt - g_base);
    g_veh = cls ? veh : 0;
    if (now_in != g_in_vehicle || cls != g_vclass) {
        int l = cls ? learned_locked(cls) : -1;   /* g_lock6 already held by gta6_poll */
        if (now_in) RLOG("in a vehicle (class %08x%s%s)\n", cls, l >= 0 ? ", learned: " : "", l >= 0 ? layer_word(l) : "");
        else if (g_in_vehicle == 1) RLOG("on foot\n");
    }
    g_in_vehicle = now_in;
    g_vclass = cls;
}

/* ---------------------------------------------------------- v0.27 gear finder */
/* Read only. Record: GearScanHdr then GTA6_SCAN_LEN bytes of the CVehicle; a 4 KB
 * page that can't be read is filled with 0xEE and flagged in page_bad. */
#include <fcntl.h>
typedef struct {
    uint32_t magic;        /* 'GSC1' */
    uint32_t len;          /* bytes after the header */
    uint64_t t_ms;         /* monotonic */
    uint64_t veh;          /* CVehicle address */
    uint32_t cls;          /* vtable RVA */
    uint8_t  r2, l2, lx, wheel_gear;
    uint32_t page_bad;     /* bit i: page i unreadable */
    uint32_t seq;
} GearScanHdr;
static int g_scan_fd = -1;
static uint32_t g_scan_seq, g_scan_bytes;
static uint64_t g_scan_last_ns;
static volatile int g_in_r2, g_in_l2, g_in_lx = 128, g_in_gear;
static uint8_t g_scan_buf[GTA6_SCAN_LEN];

void gta6_note_input(int r2, int l2, int lx, int wheel_gear) { g_in_r2 = r2; g_in_l2 = l2; g_in_lx = lx; g_in_gear = wheel_gear; }

static void scan_stop_locked(const char *why) {
    if (g_scan_fd < 0) return;
    close(g_scan_fd);
    g_scan_fd = -1;
    RLOG("gear finder stopped (%s): %u snapshots, %u KB\n", why, (unsigned)g_scan_seq, (unsigned)(g_scan_bytes / 1024));
}

static void scan_step_locked(uint64_t now) {
    if (g_scan_fd < 0 || !g_veh || g_in_vehicle != 1) return;
    if (now - g_scan_last_ns < 250000000ull) return;
    g_scan_last_ns = now;
    GearScanHdr h;
    memset(&h, 0, sizeof(h));
    h.magic = 0x31435347u; h.len = GTA6_SCAN_LEN; h.t_ms = now / 1000000ull;
    h.veh = g_veh; h.cls = g_vclass;
    h.r2 = (uint8_t)g_in_r2; h.l2 = (uint8_t)g_in_l2; h.lx = (uint8_t)g_in_lx; h.wheel_gear = (uint8_t)g_in_gear;
    h.seq = g_scan_seq;
    for (uint32_t pg = 0; pg < GTA6_SCAN_LEN / 4096; ++pg) {
        uint64_t va = g_veh + pg * 4096ull;
        uint32_t chunk = 4096 - (uint32_t)(va & 4095);   /* first chunk may be short: split at real page ends */
        uint8_t *dst = g_scan_buf + pg * 4096;
        if (phys_rw(va, dst, chunk, 0)) { memset(dst, 0xEE, chunk); h.page_bad |= 1u << pg; }
        if (chunk < 4096 && phys_rw(va + chunk, dst + chunk, 4096 - chunk, 0)) { memset(dst + chunk, 0xEE, 4096 - chunk); h.page_bad |= 1u << pg; }
    }
    if (write(g_scan_fd, &h, sizeof(h)) != (ssize_t)sizeof(h) ||
        write(g_scan_fd, g_scan_buf, sizeof(g_scan_buf)) != (ssize_t)sizeof(g_scan_buf)) {
        scan_stop_locked("write failed");
        return;
    }
    ++g_scan_seq;
    g_scan_bytes += (uint32_t)(sizeof(h) + sizeof(g_scan_buf));
    if (g_scan_seq == 1) RLOG("gear finder: first snapshot (vehicle 0x%llx class %08x)\n", (unsigned long long)g_veh, g_vclass);
    if (g_scan_bytes + sizeof(h) + sizeof(g_scan_buf) > GTA6_SCAN_MAX) scan_stop_locked("file full");
}

int gta6_gearscan(int action, const char *path, char *msg, size_t n) {
    pthread_mutex_lock(&g_lock6);
    if (action == 1) {
        scan_stop_locked("restarted");
        g_scan_fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0666);
        g_scan_seq = 0; g_scan_bytes = 0; g_scan_last_ns = 0;
        if (g_scan_fd < 0) RLOG("gear finder: can't create %s\n", path);
        else RLOG("gear finder started (read only) -> %s\n", path);
    } else if (action == 0) {
        scan_stop_locked("stopped from the web page");
    }
    int on = g_scan_fd >= 0;
    if (msg && n)
        snprintf(msg, n, "%s|%u|%u|%s|%d|%08x", on ? "on" : "off", (unsigned)g_scan_seq, (unsigned)(g_scan_bytes / 1024),
                 gta6_state_name(g_state), g_pid > 0 ? g_in_vehicle : -1, g_vclass);
    pthread_mutex_unlock(&g_lock6);
    return on;
}

void gta6_poll(uint64_t now, int is_gta6, int hooks_allowed) {
    pthread_mutex_lock(&g_lock6);
    if (now - g_last_call_ns < 50000000ull) { pthread_mutex_unlock(&g_lock6); return; }   /* 20 Hz is plenty */
    g_last_call_ns = now;
    g_hooks_allowed = hooks_allowed;
    if (!is_gta6) {
        /* Left the game (PS5 menu, another app). Only write if the same process is still there. */
        if (g_hooked && g_enabled_val && alive()) set_enabled_locked(0);
        g_hook_live = 0;
        if (g_pid > 0 && !alive()) detach_locked("game closed");
        if (g_pid <= 0) g_state = GTA6_ST_OFF;                  /* shown as off outside the game */
        else if (g_state == GTA6_ST_ACTIVE) g_state = GTA6_ST_ATTACHED;
        pthread_mutex_unlock(&g_lock6);
        return;
    }
    if (g_pid <= 0) {
        if (g_state == GTA6_ST_OFF) g_state = GTA6_ST_WAITING;
        if (now - g_last_try_ns >= 2000000000ull) { g_last_try_ns = now; try_attach_locked(); }
        pthread_mutex_unlock(&g_lock6);
        return;
    }
    if (now - g_last_poll_ns < 150000000ull) { pthread_mutex_unlock(&g_lock6); return; }
    g_last_poll_ns = now;
    if (!alive()) { detach_locked("game closed"); pthread_mutex_unlock(&g_lock6); return; }

    /* Setting changed while attached */
    if (hooks_allowed && !g_hooked && g_state == GTA6_ST_DETECT) g_state = try_hook_locked();
    if (hooks_allowed && g_hooked && g_state == GTA6_ST_DETECT) g_state = GTA6_ST_ATTACHED;
    if (!hooks_allowed && g_hooked) {
        set_enabled_locked(0);   /* the cave then runs the game's own three instructions: same as unhooked */
        if (g_state == GTA6_ST_ATTACHED || g_state == GTA6_ST_ACTIVE) g_state = GTA6_ST_DETECT;
    }

    if (g_hooked) {
        uint32_t hits = 0;
        if (state_rw(0x18, &hits, 4, 0)) { detach_locked("state unreadable"); pthread_mutex_unlock(&g_lock6); return; }
        if (hits != g_last_hits) { g_last_hits = hits; g_hit_change_ns = now; }
        g_hook_live = g_hit_change_ns && now - g_hit_change_ns < 350000000ull;
        if (now - g_last_cave_ns >= 1000000000ull) {   /* someone overwrote the cave? */
            g_last_cave_ns = now;
            uint8_t chk[sizeof(CAVE_BYTES)];
            if (!phys_rw(g_base + CAVE_RVA, chk, sizeof(chk), 0) && memcmp(chk, CAVE_BYTES, sizeof(chk))) {
                phys_rw(g_base + HOOK_RVA, (void *)ORIG_BYTES, HOOK_LEN, 1);
                RLOG("another patch overwrote the raw aim cave: hook removed, raw aim off\n");
                g_hooked = 0; g_state_pa = 0; g_enabled_val = 0; g_hook_live = 0;
                g_state = GTA6_ST_BLOCKED;
            }
        }
    }
    read_vehicle_locked();
    scan_step_locked(now);
    pthread_mutex_unlock(&g_lock6);
}

int gta6_set_wanted(int want) {
    pthread_mutex_lock(&g_lock6);
    int on = want && g_hooked && g_hooks_allowed && g_hook_live;
    uint32_t en = 0;
    if (on) {
        int hold = g_in_vehicle == 1 && g_last_mouse_ns && mono() - g_last_mouse_ns < VEH_HOLD_NS;
        en = hold ? 2u : 1u;
    }
    if (on && g_enabled_val == 0) bump_reset_locked();   /* resync: no jump from deltas made while off */
    set_enabled_locked(en);
    if (g_hooked && (g_state == GTA6_ST_ATTACHED || g_state == GTA6_ST_ACTIVE))
        g_state = on ? GTA6_ST_ACTIVE : GTA6_ST_ATTACHED;
    pthread_mutex_unlock(&g_lock6);
    return on;
}

void gta6_info(Gta6Info *o) {
    pthread_mutex_lock(&g_lock6);
    o->state = g_state;
    o->in_vehicle = g_pid > 0 ? g_in_vehicle : -1;
    o->in_menu = g_hooked ? !g_hook_live : -1;
    o->vehicle_class = g_vclass;
    o->learned_layer = g_vclass ? learned_locked(g_vclass) : -1;
    pthread_mutex_unlock(&g_lock6);
}

void gta6_feed(int dx, int dy, int sens, int yratio, int ads_pct, int invert_y, int l2_held) {
    if (!dx && !dy) return;
    pthread_mutex_lock(&g_lock6);
    if (!g_hooked || !g_enabled_val) { pthread_mutex_unlock(&g_lock6); return; }
    g_last_mouse_ns = mono();
    if (sens < 1) sens = 1; else if (sens > 50) sens = 50;
    if (yratio < 25) yratio = 25; else if (yratio > 400) yratio = 400;
    if (ads_pct < 25) ads_pct = 25; else if (ads_pct > 400) ads_pct = 400;
    double rx = SENS_SCALE * sens * (l2_held ? ads_pct / 100.0 : 1.0);
    double ry = rx * yratio / 100.0;
    g_acc_yaw -= dx * rx;
    g_acc_pitch += (invert_y ? dy : -dy) * ry;
    if (fabs(g_acc_yaw) > 1000.0 || fabs(g_acc_pitch) > 1000.0) {   /* keep float precision: resync at 0 */
        float z[2] = {0.0f, 0.0f};
        g_acc_yaw = g_acc_pitch = 0.0;
        state_rw(0x08, z, sizeof(z), 1);
        bump_reset_locked();
    } else {
        float pair[2] = {(float)g_acc_yaw, (float)g_acc_pitch};
        state_rw(0x08, pair, sizeof(pair), 1);
    }
    pthread_mutex_unlock(&g_lock6);
}

void gta6_shutdown(void) {
    pthread_mutex_lock(&g_lock6);
    scan_stop_locked("payload exit");
    /* Raw aim off. The jump stays: with enabled = 0 the cave runs exactly the game's
     * original three instructions, and rewriting live code is the riskier step. */
    if (g_hooked && alive()) set_enabled_locked(0);
    if (g_hooked) RLOG("raw aim off for exit (hook left in place, inert until the game closes)\n");
    pthread_mutex_unlock(&g_lock6);
}

#else
/* ============================================================ host / DIAG */
static int g_fake_state = GTA6_ST_OFF;
void gta6_poll(uint64_t now, int is_gta6, int hooks_allowed) { (void)now; (void)hooks_allowed; g_fake_state = is_gta6 ? GTA6_ST_WAITING : GTA6_ST_OFF; }
int  gta6_set_wanted(int want) { (void)want; return 0; }
void gta6_info(Gta6Info *o) { o->state = g_fake_state; o->in_vehicle = -1; o->in_menu = -1; o->vehicle_class = 0; o->learned_layer = -1; }
void gta6_feed(int dx, int dy, int s, int y, int a, int i, int l) { (void)dx; (void)dy; (void)s; (void)y; (void)a; (void)i; (void)l; }
void gta6_shutdown(void) {}
void gta6_note_input(int r2, int l2, int lx, int g) { (void)r2; (void)l2; (void)lx; (void)g; }
static int g_fake_scan;
int gta6_gearscan(int action, const char *path, char *msg, size_t n) {
    (void)path;
    if (action >= 0) g_fake_scan = action;
    if (msg && n) snprintf(msg, n, "%s|0|0|%s|-1|00000000", g_fake_scan ? "on" : "off", gta6_state_name(g_fake_state));
    return g_fake_scan;
}
/* host tests: learned table lookup */
int gta6_test_learned(uint32_t vt) { pthread_mutex_lock(&g_lock6); int l = learned_locked(vt); pthread_mutex_unlock(&g_lock6); return l; }
#endif
