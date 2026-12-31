/* SPDX-License-Identifier: GPL-3.0-or-later
 * PS5 Control Hub (PS5 KBM Bridge up to v0.20) — USB keyboards and mice, Xbox controllers and
 * racing wheels -> configurable mapping -> Ghostcontrol virtual DualSense.
 *
 * EXPERIMENTAL. Built as part of Ghostcontrol, not standalone.
 *
 *  - USB: kbm_usbfs (drains the single USB_FS completion queue; v0.6 fix)
 *  - Auto activation: no F8 needed once keyboard AND mouse produced input
 *  - Settings: http://<PS5>:8099, /data/ps5-control-hub/config.ini (copied once from /data/ps5-kbm)
 *  - Running game: sceSystemServiceGetAppIdOfRunningBigApp + GetAppTitleId
 *  - Native titles: receiver handed back with USB_DEVICEENUMERATE, retaken later
 *
 * Build flags:  -DKBM_DIAG_ONLY=1  read + measure only, never creates a pad.
 */
#include "kbm_bridge.h"
#include "kbm_api.h"
#include "kbm_profiles_io.h"
#include "kbm_config.h"
#include "kbm_engine.h"
#include "kbm_http.h"
#include "kbm_keys.h"
#include "kbm_usbfs.h"
#include "hid_boot.h"
#include "kbm_pad.h"
#include "kbm_gta6.h"
#include "kbm_wheel.h"
#include "kbm_migrate.h"
#include "kbm_hidfix.h"
#include "kbm_dsoff.h"
#include "kbm_netin.h"
#include "controller_xbox.h"   /* Ghostcontrol: GIP handshake + Xbox One input parsing */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <time.h>
#include <unistd.h>
#include <dev/usb/usb.h>
#include <dev/usb/usb_endian.h>
#include <dev/usb/usb_ioctl.h>
#include <ps5/kernel.h>

#ifndef KBM_DIAG_ONLY
#define KBM_DIAG_ONLY 0
#endif
#define KBM_VERSION "0.29"

extern void ghostpad_status_log(const char *fmt, ...);
#define KLOG(...) ghostpad_status_log("[KBM] " __VA_ARGS__)

/* libSceSystemService (signatures as used by ps5-payload-dev/websrv). */
extern int sceSystemServiceGetAppIdOfRunningBigApp(void);
extern int sceSystemServiceGetAppTitleId(int app_id, char *title_id);
extern int sceSystemServiceKillApp(int app_id, int how, int reason, int core_dump);
/* as in ps5-payload-sdk samples/browser (UserService is initialised by gc_main) */
extern int sceSystemServiceLaunchWebBrowser(const char *uri, void *reserved);
/* PS4/PS5 system parameter 1 = system language. Present in the SDK stubs;
 * the result is logged at startup (not assumed to work on every firmware). */
extern int sceSystemServiceParamGetInt(int param_id, int *value);
#define KBM_SYS_PARAM_LANG 1

/* Which app has focus. Verified with the diagnostics ELF on FW 11.60: the
 * output buffer is the 1st argument and its first int32 is the focused app id
 * (the game's id while playing, the system UI's id on the PS5 menu). The 2nd
 * argument gets a spare zeroed buffer in case another firmware uses it. */
extern int sceSystemServiceGetAppFocusedAppStatus(void *a, void *b);
static int focused_app_id(int *out) {
    static unsigned char b1[1024] __attribute__((aligned(16))), b2[1024] __attribute__((aligned(16)));
    memset(b1, 0, sizeof(b1)); memset(b2, 0, sizeof(b2));
    int rc = sceSystemServiceGetAppFocusedAppStatus(b1, b2);
    int32_t id; memcpy(&id, b1, sizeof(id));
    *out = id;
    return rc;
}

#if KBM_DIAG_ONLY
/* Diagnostics only: which app has focus (game vs. PS5 menu)? The signatures
 * are not documented, so both get two zeroed 1 KiB buffers (works whether the
 * output pointer is the 1st or 2nd argument) and the raw bytes are logged.
 * Not linked into the bridge ELF. */
extern int sceLncUtilGetAppFocusedAppStatus(void *a, void *b);
static void focus_probe(int big_app) {
    static unsigned char last[2][96];
    static int last_rc[2] = {0x7fffffff, 0x7fffffff};
    static unsigned char b1[1024] __attribute__((aligned(16))), b2[1024] __attribute__((aligned(16)));
    for (int k = 0; k < 2; ++k) {
        memset(b1, 0, sizeof(b1)); memset(b2, 0, sizeof(b2));
        int rc = k == 0 ? sceSystemServiceGetAppFocusedAppStatus(b1, b2) : sceLncUtilGetAppFocusedAppStatus(b1, b2);
        unsigned char cur[96];
        memcpy(cur, b1, 48); memcpy(cur + 48, b2, 48);
        if (rc == last_rc[k] && !memcmp(cur, last[k], sizeof(cur))) continue;
        last_rc[k] = rc; memcpy(last[k], cur, sizeof(cur));
        char hex[2][100];
        for (int h = 0; h < 2; ++h) {
            for (int i = 0; i < 48; ++i) snprintf(hex[h] + i * 2, 3, "%02x", cur[h * 48 + i]);
        }
        KLOG("FOCUS %s rc=0x%x big_app=0x%x a=%s b=%s\n", k == 0 ? "SystemService" : "LncUtil", (unsigned)rc, (unsigned)big_app, hex[0], hex[1]);
    }
}
#endif
#define KBM_SETTINGS_URL "http://127.0.0.1:8099/"

/* Home-screen launcher app (launcher/, ShadowMountPlus title). The bridge closes
 * it as soon as it has done its job (it only hands this ELF to elfldr). */
#define KBM_LAUNCHER_TID "PPSA51258"

#define KBM_BUS_MIN 0
#define KBM_BUS_MAX 2
#define KBM_DEV_MIN 2
#define KBM_DEV_MAX 31
/* Any USB keyboard / mouse that offers the HID boot protocol: a combo
 * receiver (one device, both interfaces) or a keyboard and a mouse on two
 * devices. Tested receiver: Logitech 046d:c534. */
#define KBM_LOGITECH_VID 0x046d
#define KBM_LOGITECH_PID 0xc534
#define KBM_SONY_VID     0x054c   /* never touch PlayStation controllers */
#define MAX_WORKERS 4      /* up to 3 keyboard/mouse devices + one Xbox controller */
#define KBM_MAX_KBM_WORKERS 3
#define KBM_POLL_MS 2
#define KBM_CFG_DIR  "/data/ps5-control-hub"   /* v0.21; was /data/ps5-kbm (PS5 KBM Bridge) */
#define KBM_CFG_PATH KBM_CFG_DIR "/config.ini"
#define KBM_PROFILES_DIR KBM_CFG_DIR "/profiles"
#define KBM_OLD_CFG_DIR "/data/ps5-kbm"           /* copied to KBM_CFG_DIR on the first v0.21 start */
/* One-shot hint from a launcher (GTAVI 60 FPS Patch): read at start, then deleted. */
#define KBM_LAUNCH_HINT KBM_CFG_DIR "/launch.ini"
#define KBM_OLD_LAUNCH_HINT KBM_OLD_CFG_DIR "/launch.ini"   /* launchers written for v0.20 */
#define KBM_LAUNCH_HINT_MAX_AGE_S 180
#define KBM_CAPTURE_TIMEOUT_S 10
/* etaHEN starts <dir>/<name>.elf at load when <name>.elf.auto_start exists. */
#define KBM_AUTOSTART_ELF    "/data/etaHEN/payloads/ps5-control-hub.elf"
#define KBM_AUTOSTART_MARKER KBM_AUTOSTART_ELF ".auto_start"
#define KBM_OLD_AUTOSTART_ELF "/data/etaHEN/payloads/ps5-kbm-bridge.elf"   /* PS5 KBM Bridge: to be replaced */

typedef struct {
    int active;
    int idx;                 /* engine owner id */
    char path[32];
    uint16_t vid, pid;
    HidBootLayout layout;    /* only the interfaces this worker took (-1 = not used) */
    KbmPadLayout pad;        /* pad.type != KBM_PAD_NONE: this worker drives an Xbox controller */
    KbmWheelId wid;          /* pad.type == KBM_PAD_WHEEL: which wheel */
} KbmWorker;

/* ---- shared state: everything below is guarded by g_lock unless noted ---- */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static KbmConfig g_cfg;
static KbmRuntime g_rt;
static KbmEngine g_engine;
static KbmApi g_api;
static int g_cfg_dirty = 0;
static uint64_t g_capture_started_ns = 0;
static uint64_t g_pending_evt_ns = 0;

static KbmWorker g_workers[MAX_WORKERS];  /* guarded by g_lock */
static int workers_busy_locked(void) {
    int n = 0;
    for (int i = 0; i < MAX_WORKERS; ++i) n += g_workers[i].active;
    return n;
}
static int kbm_workers_busy_locked(void) {     /* keyboard/mouse workers only */
    int n = 0;
    for (int i = 0; i < MAX_WORKERS; ++i) n += g_workers[i].active && g_workers[i].pad.type == KBM_PAD_NONE;
    return n;
}
static KbmPadState g_pad;                 /* latest Xbox controller / wheel state, guarded by g_lock */
static uint64_t g_wheel_switch_block_until = 0;
static KbmWheelId *g_probe_wid = NULL;       /* scanner thread only: where probe_device puts the wheel id */
static uint32_t g_wheel_captured[8];          /* wheels already recorded this session (vid:pid) */
static int wheel_captured(uint32_t key) {
    for (int i = 0; i < 8; ++i) if (g_wheel_captured[i] == key) return 1;
    return 0;
}   /* compat wheel that didn't switch: leave it alone until then */
static int g_wheel_switch_tries = 0;
static uint32_t g_pad_reports = 0;
/* Wheel diagnostics (v0.20.1), one log window at a time: what the wheel sent, and what the virtual
 * DualSense got while a wheel was connected. Printed as a WHEEL line next to INJECT. g_lock. */
typedef struct {
    uint32_t reports, dropped, frames;
    int steer_min, steer_max;          /* degrees from centre */
    int gas_max, brake_max, clutch_max;   /* % */
    uint32_t buttons;                  /* every button seen in the window */
    int lx_min, lx_max, l2_max, r2_max;   /* sent to the game */
} KbmWheelDiag;
static KbmWheelDiag g_wdiag;   /* min/max fields are valid once reports (steer) / frames (LX) > 0 */
/* v0.20.2: a real DualSense that is on keeps the game's attention, so the virtual one (and the wheel or
 * Xbox controller behind it) is ignored. The first wheel / controller of a run says so. g_lock. */
static int g_ds_hint_shown = 0;
static kbm_inject_cb g_inject;
static kbm_notify_cb g_notify;
static volatile int g_injection_enabled = 0;
/* GTA VI raw aim: the inject thread decides, the USB threads feed mouse deltas */
static volatile int g_raw_active = 0, g_raw_l2 = 0, g_raw_sens = 8, g_raw_yratio = 100, g_raw_ads = 100, g_raw_invy = 0;
static volatile uint32_t g_gta6_class = 0;     /* vehicle class the player sits in (0 = none) */
#define KBM_GTA6_LEARNED KBM_CFG_DIR "/gta6_vehicles.txt"
static volatile int g_activation_requested = 0;
/* F12 toggle mode (v0.20): F12 = virtual DualSense on / off, Shift+F12 = quit.
 * g_hint_f12: this session only, from the launch hint (-1 = follow the setting).
 * g_standby: started without the virtual DualSense; F12 (or F8) creates it. */
static int g_hint_f12 = -1;
static volatile int g_standby = 0;
static char g_launch_from[32];
static volatile int g_stop_requested = 0;
static volatile int g_running = 0;
static volatile int g_want_capture = 1;  /* 0 while a native title runs */
static volatile uint64_t g_diag_release_until = 0;
static volatile uint64_t g_keyboard_activity = 0;
static volatile uint64_t g_mouse_activity = 0;
static volatile uint64_t g_last_input_ns = 0;
static volatile uint32_t g_win_kb = 0, g_win_mouse = 0;
static uint64_t g_start_ns = 0;
/* Retake hardening (v0.13). After handing the devices to the PS5 its drivers
 * need a few seconds to re-enumerate and attach; taking them back in the
 * middle of that can leave an interface half-owned (keyboard OK, mouse dead). */
#define KBM_RETAKE_SETTLE_NS 5000000000ull
static volatile uint64_t g_released_ns = 0;     /* last USB_DEVICEENUMERATE */
static volatile int g_retake_req = 0;           /* F8 / web UI: drop and take the devices again (no release) */
static volatile uint32_t g_kb_since_take = 0, g_mouse_since_take = 0;
static volatile uint64_t g_take_ns = 0;
static int g_mouse_hint_done = 0;
static int g_take_count = 0;

static uint64_t mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
static void sleep_ns(uint64_t ns) {
    struct timespec ts = { (time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull) };
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {}
}
static void lock(void *u) { (void)u; pthread_mutex_lock(&g_lock); }
static void unlock(void *u) { (void)u; pthread_mutex_unlock(&g_lock); }
#define NOTIFY(...) do { if (g_notify) g_notify(__VA_ARGS__); } while (0)
static int g_sys_lang = KBM_LANG_AUTO;          /* detected PS5 system language */
static int lang_en(void) { return kbm_lang_effective(&g_cfg, g_sys_lang) == KBM_LANG_EN; }
const char *kbm_tr(const char *es, const char *en) { return lang_en() ? en : es; }
static int f12_toggle_on(void) { return g_hint_f12 >= 0 ? g_hint_f12 : g_cfg.f12_toggle; }
/* Same arguments for both formats. */
#define NOTIFY2(es, en, ...) do { if (g_notify) g_notify(lang_en() ? (en) : (es), __VA_ARGS__); } while (0)

static void set_status(const char *s) { snprintf(g_rt.status, sizeof(g_rt.status), "%s", s); }
static void refresh_status_locked(void) {
    if (g_stop_requested) set_status("stopped");
    else if (!g_want_capture) set_status("native");
    else if (g_diag_release_until) set_status("released");
    else if (KBM_DIAG_ONLY) set_status("diag");
    else if (g_rt.paused) set_status("paused");
    else if (g_rt.vda && (g_rt.receiver || g_pad.connected)) set_status("active");
    else if (g_standby && !g_activation_requested) set_status("standby");
    else set_status("waiting");
    g_rt.f12_toggle = f12_toggle_on();
}

/* ---------------------------------------------------------------- config */
/* PS key during a game: the PS5 menu is on screen while the game stays open.
 * g_overlay switches to the menu profile until the PS key is pressed again
 * or the running title changes. */
static int g_overlay = 0, g_overlay_saved_layer = KBM_LAYER_FOOT;
static unsigned g_ps_seen = 0;
static int g_focus_ok = -1;   /* focus API: -1 not tried, 0 failed (PS-key fallback), 1 works */

static void apply_profile_locked(const char *title) {
    kbm_runtime_set_title(&g_rt, &g_cfg, title);
    if (g_overlay && title && title[0] && kbm_config_profile_c(&g_cfg, "ps_menu")) {
        snprintf(g_rt.profile, sizeof(g_rt.profile), "ps_menu");
        snprintf(g_rt.title_source, sizeof(g_rt.title_source), "overlay");
        g_rt.has_layers = 0;
        g_rt.mouse_dpad = 1;
    }
    g_rt.overlay = g_overlay && title && title[0];
    const KbmProfile *p = kbm_config_profile_c(&g_cfg, g_rt.profile);
    if (!p) p = &g_cfg.p[0];
    KbmMapping m;
    kbm_profile_to_mapping(p, &m);
    m.pointer_sens = g_cfg.pointer_sens;
    g_engine.map = m;
    kbm_set_layer(&g_engine, g_engine.layer);   /* back to on foot if this profile has no layers */
    g_rt.has_layers = m.has_layers ? (int)m.layers : 0;
    g_rt.layer = g_engine.layer;
    g_rt.hz = kbm_config_effective_hz(&g_cfg);
}

/* lock held */
static void set_overlay_locked(int on, const char *why) {
    if (on == g_overlay) return;
    if (on) g_overlay_saved_layer = g_engine.layer;
    g_overlay = on;
    kbm_reset_motion(&g_engine);
    apply_profile_locked(g_rt.title);
    if (!on) kbm_set_layer(&g_engine, g_overlay_saved_layer);
    g_rt.layer = g_engine.layer;
    KLOG("%s: %s profile (%s)\n", g_rt.title, on ? "PS5 menu" : "game", why);
}

static void config_changed(void *u) {   /* lock held */
    (void)u;
    apply_profile_locked(g_rt.title);
    refresh_status_locked();   /* f12_toggle may have changed */
    g_cfg_dirty = 1;
}

static void save_config(void) {
    static char buf[32768];
    pthread_mutex_lock(&g_lock);
    int n = kbm_config_write(&g_cfg, buf, sizeof(buf));
    g_cfg_dirty = 0;
    pthread_mutex_unlock(&g_lock);
    if (n <= 0) { KLOG("config too large to save\n"); return; }
    mkdir(KBM_CFG_DIR, 0755);
    int fd = open(KBM_CFG_DIR "/config.ini.tmp", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { KLOG("config save open errno=%d\n", errno); return; }
    ssize_t w = write(fd, buf, (size_t)n);
    close(fd);
    if (w != n || rename(KBM_CFG_DIR "/config.ini.tmp", KBM_CFG_PATH) != 0)
        KLOG("config save failed errno=%d\n", errno);
}

static void log_line(void *u, const char *m) { (void)u; KLOG("%s\n", m); }

static void load_config(void) {
    static char buf[32768];
    kbm_config_defaults(&g_cfg);
    int ncustom = kbm_profiles_load_dir(&g_cfg, KBM_PROFILES_DIR, log_line, NULL);   /* before the INI: its tweaks apply on top */
    if (ncustom) KLOG("%d custom profile(s) from %s\n", ncustom, KBM_PROFILES_DIR);
    int fd = open(KBM_CFG_PATH, O_RDONLY);
    if (fd < 0) { KLOG("no %s yet: using defaults (PC-style RE keys)\n", KBM_CFG_PATH); g_cfg_dirty = 1; return; }
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) { g_cfg_dirty = 1; return; }
    buf[n] = 0;
    int applied = kbm_config_parse(&g_cfg, buf);
    KLOG("config loaded: %d settings, default profile=%s, %d remembered games\n",
         applied, g_cfg.default_profile, g_cfg.n_titles);
}

/* A launcher can ask for this session only: F12 toggle mode and / or standby (no virtual
 * DualSense until F12). The file is deleted once read and ignored when it is old. */
static void read_launch_hint(void) {
    struct stat st;
    const char *path = KBM_LAUNCH_HINT;
    if (stat(path, &st) != 0) { path = KBM_OLD_LAUNCH_HINT; if (stat(path, &st) != 0) return; }
    char buf[512];
    ssize_t n = -1;
    int fd = open(path, O_RDONLY);
    if (fd >= 0) { n = read(fd, buf, sizeof(buf) - 1); close(fd); }
    if (unlink(path) != 0) KLOG("launch hint: could not delete %s errno=%d\n", path, errno);
    if (n <= 0) return;
    buf[n] = 0;
    long age = (long)(time(NULL) - st.st_mtime);
    if (age < -60 || age > KBM_LAUNCH_HINT_MAX_AGE_S) { KLOG("launch hint ignored (%ld s old)\n", age); return; }
    KbmLaunchHint h;
    if (kbm_launch_hint_parse(buf, &h) <= 0) return;
    g_hint_f12 = h.f12_toggle;
    g_standby = KBM_DIAG_ONLY ? 0 : h.standby;
    snprintf(g_launch_from, sizeof(g_launch_from), "%s", h.from[0] ? h.from : "launcher");
    snprintf(g_rt.launched_by, sizeof(g_rt.launched_by), "%s", g_launch_from);
    refresh_status_locked();   /* before the threads start: no lock needed yet */
    KLOG("launch hint from %s: f12_toggle=%d standby=%d (this session only)\n", g_launch_from, h.f12_toggle, g_standby);
}

/* ---------------------------------------------------------------- API glue */
static void capture_start(void *u) {   /* lock held */
    (void)u;
    kbm_capture_arm(&g_engine);
    g_capture_started_ns = mono_ns();
}
static void capture_cancel(void *u) { (void)u; kbm_capture_cancel(&g_engine); }

/* Pointer mode: mouse drives the PS5 browser cursor. lock held. */
static volatile int g_pointer_notify = -1;   /* -1 none, 0 off, 1 on: shown by the watcher */
static volatile int g_open_settings_req = 0;  /* F11: the watcher opens the settings page */
static volatile int g_stick_notify = -1;     /* GTA VI F7: -1 none, 0 off, 1 on */
static int g_stick_mode = 0;                 /* lock held */
static void set_stick_locked(int on, const char *why) {
    if (g_stick_mode == on) return;
    g_stick_mode = on;
    g_rt.stick_mode = on;
    kbm_reset_motion(&g_engine);
    g_stick_notify = on;
    KLOG("stick mode %s (%s)\n", on ? "ON" : "off", why);
}
static void set_pointer_locked(int on, const char *why) {
    if (g_engine.pointer_mode == on) return;
    g_engine.pointer_mode = on;
    g_rt.pointer_mode = on;
    kbm_reset_motion(&g_engine);
    g_pointer_notify = on;
    KLOG("pointer mode %s (%s)\n", on ? "ON" : "off", why);
}
static const char *layer_name(int l) {
    return l == KBM_LAYER_VEHICLE ? "car" : l == KBM_LAYER_BIKE ? "bike" : l == KBM_LAYER_AIR ? "aircraft" : "on foot";
}
static void api_set_pointer(void *u, int on) { (void)u; set_pointer_locked(on, "web UI"); }
static void api_set_stick(void *u, int on) { (void)u; set_stick_locked(on, "web UI"); }
/* F6 (soldsawn's ps5-gta6-rawaim, Issue #2): the virtual DualSense is deleted so a real DualSense
 * can take over; F6 again creates it again. gc_main.c does the delete / create. lock held. */
static volatile int g_pause_notify = -1;
static void set_paused_locked(int on, const char *why) {
    if (g_rt.paused == on) return;
    g_rt.paused = on;
    kbm_reset_motion(&g_engine);
    refresh_status_locked();
    g_pause_notify = on;
    KLOG("bridge %s (%s)\n", on ? "PAUSED: virtual DualSense off" : "RESUMED", why);
}
static void api_set_paused(void *u, int on) { (void)u; set_paused_locked(on, "web UI"); }
static void api_set_layer(void *u, int layer) {   /* lock held */
    (void)u;
    kbm_set_layer(&g_engine, layer);
    g_rt.layer = g_engine.layer;
    KLOG("MODE -> %s (web UI)\n", layer_name(g_engine.layer));
}
static void api_stop(void *u) { (void)u; g_stop_requested = 1; KLOG("stop requested from web UI\n"); }
#define KBM_LOG_PATH "/data/ghostpad/gc_status.log"
/* Diagnostics report, system part: firmware, devices held, tail of the log. */
static int api_diag_extra(void *u, char *buf, size_t n) {
    (void)u;
    size_t len = 0;
    #define APP(...) do { if (len < n) { int _w = snprintf(buf + len, n - len, __VA_ARGS__); if (_w > 0) len += (size_t)_w < n - len ? (size_t)_w : n - len - 1; } } while (0)
    uint32_t fw = kernel_get_fw_version();
    APP("--- system ---\nfirmware: 0x%08x (%x.%02x)\nuptime_s: %llu\nfocus_api: %d\nsystem_language: %d\ntakes: %d\nreleased_s_ago: %llu\n",
        (unsigned)fw, (unsigned)(fw >> 24), (unsigned)((fw >> 16) & 0xff), (unsigned long long)((mono_ns() - g_start_ns) / 1000000000ull),
        g_focus_ok, g_sys_lang, g_take_count,
        g_released_ns ? (unsigned long long)((mono_ns() - g_released_ns) / 1000000000ull) : 0ull);
    pthread_mutex_lock(&g_lock);
    for (int i = 0; i < MAX_WORKERS; ++i) {
        const KbmWorker *w = &g_workers[i];
        if (w->active) APP("device %d: %s %04x:%04x%s%s%s%s\n", i, w->path, w->vid, w->pid,
                           w->layout.keyboard_ep >= 0 ? " keyboard" : "", w->layout.mouse_ep >= 0 ? " mouse" : "",
                           w->pad.type != KBM_PAD_NONE ? " " : "", kbm_pad_name(w->pad.type));
    }
    pthread_mutex_unlock(&g_lock);
    APP("reports since last take: keyboard=%u mouse=%u; controller reports=%u\n", (unsigned)g_kb_since_take, (unsigned)g_mouse_since_take, (unsigned)g_pad_reports);
    int fd = open(KBM_LOG_PATH, O_RDONLY);
    if (fd >= 0) {
        off_t size = lseek(fd, 0, SEEK_END);
        size_t want = 24 * 1024;
        if (len + want + 64 > n) want = n > len + 64 ? n - len - 64 : 0;
        off_t from = size > (off_t)want ? size - (off_t)want : 0;
        APP("\n--- %s (last %u KB of %lld) ---\n", KBM_LOG_PATH, (unsigned)(want / 1024), (long long)size);
        if (want && lseek(fd, from, SEEK_SET) >= 0) {
            ssize_t r = read(fd, buf + len, want < n - len - 1 ? want : n - len - 1);
            if (r > 0) {
                size_t start = 0;
                if (from > 0) { while (start < (size_t)r && buf[len + start] != '\n') ++start; if (start < (size_t)r) ++start; }
                memmove(buf + len, buf + len + start, (size_t)r - start);
                len += (size_t)r - start;
                buf[len] = 0;
            }
        }
        close(fd);
    } else APP("\n(no %s)\n", KBM_LOG_PATH);
    #undef APP
    return (int)len;
}
static void api_activate(void *u) {   /* web UI: same as F12 in standby / F8 */
    (void)u;
    if (KBM_DIAG_ONLY) return;
    pthread_mutex_lock(&g_lock);
    g_standby = 0;
    if (!g_activation_requested) { g_activation_requested = 1; KLOG("activation requested from web UI\n"); }
    set_paused_locked(0, "web UI");
    refresh_status_locked();
    pthread_mutex_unlock(&g_lock);
}
#define KBM_GEARSCAN_FILE KBM_CFG_DIR "/gearscan.bin"
static int api_gearscan(void *u, int action, char *msg, size_t n) { (void)u; return gta6_gearscan(action, KBM_GEARSCAN_FILE, msg, n); }
static void api_retake(void *u) { (void)u; if (!g_retake_req) { g_retake_req = 1; KLOG("reconnect keyboard and mouse requested from web UI\n"); } }

static int file_exists(const char *p) { struct stat st; return stat(p, &st) == 0; }
static void refresh_autostart(void) {
    int avail = file_exists(KBM_AUTOSTART_ELF), on = avail && file_exists(KBM_AUTOSTART_MARKER);
    int etahen = file_exists("/data/etaHEN");
    pthread_mutex_lock(&g_lock);
    g_rt.etahen = etahen;
    g_rt.autostart_avail = avail;
    g_rt.autostart_on = on;
    pthread_mutex_unlock(&g_lock);
}
static int api_set_autostart(void *u, int on, char *msg, size_t n) {
    (void)u;
    if (!file_exists(KBM_AUTOSTART_ELF)) {
        if (file_exists(KBM_OLD_AUTOSTART_ELF))
            snprintf(msg, n, "%s", kbm_tr("Cambia ps5-kbm-bridge.elf por ps5-control-hub.elf en /data/etaHEN/payloads/ (FTP)",
                                          "Replace ps5-kbm-bridge.elf with ps5-control-hub.elf in /data/etaHEN/payloads/ (FTP)"));
        else snprintf(msg, n, "%s", kbm_tr("Primero copia ps5-control-hub.elf a /data/etaHEN/payloads/ por FTP",
                                           "First copy ps5-control-hub.elf to /data/etaHEN/payloads/ over FTP"));
        return -1;
    }
    int rc = 0;
    if (on) {
        int fd = open(KBM_AUTOSTART_MARKER, O_WRONLY | O_CREAT, 0644);
        if (fd < 0) rc = -1; else close(fd);
    } else if (file_exists(KBM_AUTOSTART_MARKER) && unlink(KBM_AUTOSTART_MARKER) != 0) {
        rc = -1;
    }
    if (rc) snprintf(msg, n, "no se pudo cambiar el autoarranque (errno %d)", errno);
    else KLOG("etaHEN autostart %s\n", on ? "ENABLED" : "disabled");
    refresh_autostart();
    return rc;
}

static void ds_check_locked(void);   /* real DualSense off, below */
static void ds_auto_resume_locked(void);
static void switch_combo_locked(void);

/* ---------------------------------------------------------------- GTA VI */
/* The game tells on foot / in a vehicle (read only, see kbm_gta6.c); the layer follows.
 * Paused / map (camera hook idle) and F7 stick mode use the on-foot layer: WASD = left stick.
 * In a vehicle: the mode learned for that vehicle class, else car. The vehicle-mode key
 * (B in GTA VI) still picks bike / aircraft, and that choice is remembered per class. lock held. */
static void gta6_auto_layer_locked(int is_gta6, const Gta6Info *gi) {
    static int prev_in = -1, prev_forced = 0, veh_layer = KBM_LAYER_VEHICLE;
    static uint32_t prev_cls = 0;
    int use = is_gta6 && !g_overlay && gi->in_vehicle >= 0 && g_engine.map.has_layers;
    g_rt.gta6_vehicle = is_gta6 ? gi->in_vehicle : -1;
    g_rt.gta6_class = gi->vehicle_class;
    snprintf(g_rt.gta6, sizeof(g_rt.gta6), "%s", gta6_state_name(gi->state));
    g_gta6_class = gi->in_vehicle == 1 ? gi->vehicle_class : 0;
    if (!use) {
        g_engine.auto_layer = 0;
        g_engine.in_vehicle = 0;
        prev_in = -1;
        return;
    }
    g_engine.auto_layer = 1;
    int forced = gi->in_menu == 1 || g_stick_mode;
    g_engine.in_vehicle = !forced && gi->in_vehicle == 1;
    int want = KBM_LAYER_FOOT;
    if (!forced && gi->in_vehicle == 1) {
        if (prev_in != 1 || gi->vehicle_class != prev_cls) {
            int l = gi->learned_layer;
            veh_layer = l == KBM_LAYER_FOOT ? KBM_LAYER_FOOT :   /* e.g. the wheelchair (issue #2) */
                        (l >= KBM_LAYER_VEHICLE && l != KBM_LAYER_BOTH && (g_engine.map.layers & KBM_LAYER_BIT(l))) ? l : KBM_LAYER_VEHICLE;
        } else if (!prev_forced) {
            veh_layer = g_engine.layer;   /* the player picked another mode with the key (on foot too) */
        }
        want = veh_layer;
    }
    if (g_engine.layer != want) {
        kbm_set_layer(&g_engine, want);
        g_rt.layer = g_engine.layer;
        KLOG("AUTO-LAYER -> %s%s\n", layer_name(g_engine.layer),
             gi->in_menu == 1 ? " (paused / map)" : g_stick_mode ? " (F7 stick mode)" : "");
    }
    prev_in = gi->in_vehicle;
    prev_cls = gi->vehicle_class;
    prev_forced = forced;
}

/* ---------------------------------------------------------------- injector */
static void *inject_thread(void *unused) {
    (void)unused;
    uint64_t next = mono_ns(), next_stats = 0;
    KbmSamples ins = {0}, e2i = {0};
    int was_enabled = 0;
    uint64_t frames = 0;
    while (g_running && !g_stop_requested) {
        pthread_mutex_lock(&g_lock);
        int hz = kbm_config_effective_hz(&g_cfg);
        pthread_mutex_unlock(&g_lock);
        const uint64_t period = 1000000000ull / (uint64_t)hz;
        if (!g_injection_enabled || g_rt.paused) {
            if (g_rt.paused) {                    /* keep GTA VI raw aim off while the real DualSense plays */
                pthread_mutex_lock(&g_lock);
                int is_gta6 = !strcmp(g_rt.title, GTA6_TITLE_ID), hooks = g_cfg.game_hooks;
                switch_combo_locked();            /* v0.25: Create + Options held */
                ds_auto_resume_locked();          /* v0.24: wheel pressed -> back from the DualSense */
                pthread_mutex_unlock(&g_lock);
                gta6_poll(mono_ns(), is_gta6, hooks);
                gta6_set_wanted(0);
                g_raw_active = 0;
            }
            was_enabled = 0;
            sleep_ns(16000000); next = mono_ns(); continue;
        }
        if (!was_enabled) {
            was_enabled = 1;
            pthread_mutex_lock(&g_lock);
            kbm_reset_motion(&g_engine);
            g_pending_evt_ns = 0;
            pthread_mutex_unlock(&g_lock);
            next_stats = mono_ns() + 5000000000ull;
        }
        KbmFrame f;
        ScePadData pad;
        uint64_t now = mono_ns(), evt;
        pthread_mutex_lock(&g_lock);
        kbm_frame(&g_engine, now, &f);
        if (g_raw_active) { f.rx = 128; f.ry = 128; }   /* GTA VI raw aim turns the camera: no mouse stick */
        switch_combo_locked();                   /* v0.25: Create + Options held 1 s switches */
        kbm_pad_merge(&f, &g_pad);               /* Xbox controller on top of keyboard/mouse */
        if (kbm_combo_held(g_pad.buttons)) f.buttons &= ~(KBM_BTN_CREATE | KBM_BTN_OPTIONS);   /* not for the game */
        if (g_rt.wheel) {                        /* WHEEL line: what the game got while a wheel is connected */
            if (!g_wdiag.frames) g_wdiag.lx_min = g_wdiag.lx_max = f.lx;
            else { if (f.lx < g_wdiag.lx_min) g_wdiag.lx_min = f.lx; if (f.lx > g_wdiag.lx_max) g_wdiag.lx_max = f.lx; }
            if (f.l2 > g_wdiag.l2_max) g_wdiag.l2_max = f.l2;
            if (f.r2 > g_wdiag.r2_max) g_wdiag.r2_max = f.r2;
            ++g_wdiag.frames;
        }
        /* PS leaves the browser: hand the mouse back to the camera */
        if (g_engine.pointer_mode && (f.buttons & KBM_BTN_PS)) set_pointer_locked(0, "PS button");
        evt = g_pending_evt_ns;
        g_pending_evt_ns = 0;
        int is_gta6 = !strcmp(g_rt.title, GTA6_TITLE_ID);
        int hooks = g_cfg.game_hooks;
        int want_raw = is_gta6 && !g_overlay && !g_engine.pointer_mode && !g_engine.map.mouse_dpad &&
                       !g_engine.calib_active && !g_stick_mode && !(f.buttons & KBM_BTN_L1);  /* L1: weapon wheel */
        int in_gear = g_rt.wheel_gear;
        int r_sens = g_engine.map.sens, r_yratio = g_engine.map.yratio, r_ads = g_engine.map.ads_pct, r_invy = g_engine.map.invert_y;
        pthread_mutex_unlock(&g_lock);

        gta6_note_input(f.r2, f.l2, f.lx, in_gear);
        gta6_poll(now, is_gta6, hooks);
        int raw_on = gta6_set_wanted(want_raw);
        Gta6Info gi;
        gta6_info(&gi);
        pthread_mutex_lock(&g_lock);
        gta6_auto_layer_locked(is_gta6, &gi);
        pthread_mutex_unlock(&g_lock);
        g_raw_sens = r_sens; g_raw_yratio = r_yratio; g_raw_ads = r_ads; g_raw_invy = r_invy;
        g_raw_l2 = (f.buttons & KBM_BTN_L2) != 0;
        g_raw_active = raw_on;
        memset(&pad, 0, sizeof(pad));
        pad.buttons = f.buttons;
        pad.leftStick.x = f.lx;  pad.leftStick.y = f.ly;
        pad.rightStick.x = f.rx; pad.rightStick.y = f.ry;
        pad.analogButtons.l2 = f.l2; pad.analogButtons.r2 = f.r2;
        pad.quat.w = 1.0f;
        pad.connected = 1;
        uint64_t t0 = mono_ns();
        g_inject(&pad);
        uint64_t t1 = mono_ns();
        ++frames;
        kbm_samples_add(&ins, (uint32_t)((t1 - t0) / 1000u));
        if (evt && t1 > evt) kbm_samples_add(&e2i, (uint32_t)((t1 - evt) / 1000u));
        if (t1 >= next_stats) {
            uint32_t n1, a50, a95, a99, amx, n2, b50, b95, b99, bmx;
            kbm_samples_take(&ins, &n1, &a50, &a95, &a99, &amx);
            kbm_samples_take(&e2i, &n2, &b50, &b95, &b99, &bmx);
            pthread_mutex_lock(&g_lock);
            if (n2) { g_rt.e2i_p50_us = b50; g_rt.e2i_p95_us = b95; }
            KbmWheelDiag wd = g_wdiag;
            memset(&g_wdiag, 0, sizeof(g_wdiag));
            int w_layers = g_engine.map.has_layers, w_layer = g_engine.layer;
            pthread_mutex_unlock(&g_lock);
            int long_window = (t1 - g_start_ns) > 120000000000ull;
            KLOG("INJECT %ds hz=%d frames=%u insert_us p50=%u p95=%u max=%u | usb_event->insert_us n=%u p50=%u p95=%u p99=%u max=%u | total=%llu\n",
                 long_window ? 60 : 5, hz, n1, a50, a95, amx, n2, b50, b95, b99, bmx, (unsigned long long)frames);
            if (wd.reports || wd.dropped || wd.frames) {
                /* steering / pedals the wheel sent vs what the virtual DualSense got (LX 128 = centre) */
                unsigned secs = long_window ? 60u : 5u;
                KLOG("WHEEL %us t=%llus reports=%u (%u/s) dropped=%u steer=%d..%d deg gas<=%d%% brake<=%d%% clutch<=%d%% buttons=0x%05x mode=%s"
                     " | to game: LX %d..%d L2<=%d R2<=%d (%u frames)\n",
                     secs, (unsigned long long)((t1 - g_start_ns) / 1000000000ull), wd.reports, wd.reports / secs, wd.dropped,
                     wd.reports ? wd.steer_min : 0, wd.reports ? wd.steer_max : 0, wd.gas_max, wd.brake_max, wd.clutch_max,
                     (unsigned)wd.buttons, w_layers ? layer_name(w_layer) : "no vehicle modes",
                     wd.frames ? wd.lx_min : 128, wd.frames ? wd.lx_max : 128, wd.l2_max, wd.r2_max, wd.frames);
            }
            next_stats = t1 + (long_window ? 60000000000ull : 5000000000ull);
        }
        next += period;
        now = mono_ns();
        if (next > now) sleep_ns(next - now);
        else next = now;
    }
    return NULL;
}

/* ---------------------------------------------------------------- probe */
#define PROBE_BOOT 1
#define PROBE_PAD  2
/* Bitmask: PROBE_BOOT = boot keyboard/mouse interfaces, PROBE_PAD = Xbox controller interface. */
/* USB product string (ASCII part), for telling a Hori wheel from a Hori pad. */
static void usb_product_string(int fd, const struct usb_device_descriptor *dev, char *out, size_t n) {
    out[0] = 0;
    if (!dev->iProduct || n < 2) return;
    uint8_t raw[128];
    struct usb_gen_descriptor g;
    memset(&g, 0, sizeof(g));
    g.ugd_data = raw; g.ugd_maxlen = sizeof(raw);
    g.ugd_string_index = dev->iProduct; g.ugd_lang_id = 0x0409;
    if (ioctl(fd, USB_GET_STRING_DESC, &g) != 0 || raw[1] != 3) return;
    size_t k = 0;
    for (int i = 2; i + 1 < raw[0] && i + 1 < (int)sizeof(raw) && k + 1 < n; i += 2)
        out[k++] = raw[i] >= 0x20 && raw[i] < 0x7f && !raw[i + 1] ? (char)raw[i] : '?';
    out[k] = 0;
}

/* Devices the bridge doesn't use, logged once each (a new wheel / pad shows up in the log). */
static void log_unused_once(const char *path, uint16_t vid, uint16_t pid, const uint8_t *d, size_t n) {
    static uint32_t seen[24];
    static char seen_path[24][16];
    uint32_t key = (uint32_t)vid << 16 | pid;
    for (int i = 0; i < 24; ++i) if (seen[i] == key && !strcmp(seen_path[i], path)) return;
    int slot = -1;
    for (int i = 0; i < 24 && slot < 0; ++i) if (!seen[i]) slot = i;
    if (slot < 0) return;   /* table full: stay quiet rather than log every second */
    seen[slot] = key;
    snprintf(seen_path[slot], sizeof(seen_path[slot]), "%s", path);
    char cls[96]; size_t k = 0; cls[0] = 0;
    for (size_t i = 0; i + 2 <= n && k + 12 < sizeof(cls);) {
        uint8_t len = d[i];
        if (len < 2 || len > n - i) break;
        if (d[i + 1] == 4 && len >= 9 && d[i + 3] == 0) k += (size_t)snprintf(cls + k, sizeof(cls) - k, "%s%02x/%02x/%02x", k ? " " : "", d[i + 5], d[i + 6], d[i + 7]);
        i += len;
    }
    KLOG("USB %04x:%04x at %s not used (interfaces class/sub/proto: %s)\n", vid, pid, path, cls[0] ? cls : "?");
}

static int probe_device(const char *path, HidBootLayout *layout, KbmPadLayout *pad, uint16_t *vid_out, uint16_t *pid_out) {
    HidBootLayout dummy;
    if (!layout) layout = &dummy;
    if (pad) { memset(pad, 0, sizeof(*pad)); pad->type = KBM_PAD_NONE; pad->iface = pad->ep_in = pad->ep_out = -1; }
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return 0;
    uint8_t data[2048];
    struct usb_gen_descriptor ugd;
    memset(&ugd, 0, sizeof(ugd));
    ugd.ugd_data = data;
    ugd.ugd_maxlen = sizeof(data);
    struct usb_device_descriptor dev;
    memset(&dev, 0, sizeof(dev));
    int have = ioctl(fd, USB_GET_DEVICE_DESC, &dev) == 0 && UGETW(dev.idVendor) != KBM_SONY_VID;
    int desc = have && ioctl(fd, USB_GET_FULL_DESC, &ugd) == 0 && ugd.ugd_actlen <= sizeof(data);
    int ok = 0;
    KbmWheelId wid;
    uint16_t vid = have ? UGETW(dev.idVendor) : 0, pid = have ? UGETW(dev.idProduct) : 0;
    char product[64] = "";
    KbmPadLayout xl;
    int xinput = desc && kbm_pad_find(data, ugd.ugd_actlen, &xl) && xl.type == KBM_PAD_X360;
    if (have && vid == KBM_HORI_VID) usb_product_string(fd, &dev, product, sizeof(product));
    int is_wheel = have && kbm_wheel_identify(vid, pid, UGETW(dev.bcdDevice), product, xinput, &wid);
    if (is_wheel && (wid.mode == KBM_WHEEL_COMPAT || wid.mode == KBM_WHEEL_G923_PS) && mono_ns() < g_wheel_switch_block_until)
        is_wheel = 0;   /* a mode switch just failed: don't retry every second */
    if (is_wheel && wid.mode == KBM_WHEEL_CAPTURE && wheel_captured((uint32_t)vid << 16 | pid))
        is_wheel = 0;   /* recorded once already this session */
    if (desc && !is_wheel && hid_boot_find(data, ugd.ugd_actlen, layout)) ok |= PROBE_BOOT;
    if (desc && pad && !is_wheel && kbm_pad_find(data, ugd.ugd_actlen, pad)) ok |= PROBE_PAD;
    if (desc && pad && is_wheel) {
        int found = wid.mode == KBM_WHEEL_XINPUT ? xinput && (*pad = xl, 1) : kbm_wheel_find_iface(data, ugd.ugd_actlen, pad);
        if (found) {
            pad->type = KBM_PAD_WHEEL;
            if (g_probe_wid) *g_probe_wid = wid;
            ok |= PROBE_PAD;
        }
    }
    if (have && desc && !ok && pad) log_unused_once(path, vid, pid, data, ugd.ugd_actlen);
    if (vid_out) *vid_out = have ? UGETW(dev.idVendor) : 0;
    if (pid_out) *pid_out = have ? UGETW(dev.idProduct) : 0;
    close(fd);
    return ok;
}
static int probe_boot_device(const char *path, HidBootLayout *layout, uint16_t *vid_out, uint16_t *pid_out) {
    return probe_device(path, layout, NULL, vid_out, pid_out) & PROBE_BOOT;
}

/* After a release: does the PS5 own the interfaces again? (0 = driver attached) */
static void log_native_driver_state(void) {
    int found = 0;
    for (int bus = KBM_BUS_MIN; bus <= KBM_BUS_MAX; bus++) {
        for (int dev = KBM_DEV_MIN; dev <= KBM_DEV_MAX; dev++) {
            char path[32];
            HidBootLayout l;
            snprintf(path, sizeof(path), "/dev/ugen%d.%d", bus, dev);
            if (!probe_boot_device(path, &l, NULL, NULL)) continue;
            int fd = open(path, O_RDONLY | O_NONBLOCK);
            if (fd < 0) continue;
            int a = l.keyboard_iface, b = l.mouse_iface;
            int ka = a >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &a) == 0;
            int ma = b >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &b) == 0;
            close(fd);
            KLOG("RELEASE check %s: PS5 driver keyboard=%s mouse=%s\n", path,
                 l.keyboard_iface < 0 ? "-" : ka ? "ATTACHED" : "none", l.mouse_iface < 0 ? "-" : ma ? "ATTACHED" : "none");
            found = 1;
        }
    }
    if (!found) KLOG("RELEASE check: no keyboard/mouse visible yet (still re-enumerating?)\n");
}

static int set_boot_protocol(int fd, int iface) {
    struct usb_ctl_request req;
    memset(&req, 0, sizeof(req));
    req.ucr_request.bmRequestType = UT_WRITE_CLASS_INTERFACE;
    req.ucr_request.bRequest = 0x0b;
    USETW(req.ucr_request.wValue, 0);
    USETW(req.ucr_request.wIndex, (uint16_t)iface);
    USETW(req.ucr_request.wLength, 0);
    return ioctl(fd, USB_DO_REQUEST, &req);
}
static int sys_ioctl(int fd, unsigned long req, void *arg) { return ioctl(fd, req, arg); }

/* HID GET_PROTOCOL: 0 = boot, 1 = report, -1 = request failed. */
static int get_protocol(int fd, int iface) {
    struct usb_ctl_request req;
    uint8_t v = 0xff;
    memset(&req, 0, sizeof(req));
    req.ucr_data = &v;
    req.ucr_request.bmRequestType = UT_READ_CLASS_INTERFACE;
    req.ucr_request.bRequest = 0x03;
    USETW(req.ucr_request.wValue, 0);
    USETW(req.ucr_request.wIndex, (uint16_t)iface);
    USETW(req.ucr_request.wLength, 1);
    if (ioctl(fd, USB_DO_REQUEST, &req) != 0) return -1;
    return v;
}
/* SET_PROTOCOL(boot) and check it stuck (a PS5 driver that was still attaching
 * may have switched the interface back to report protocol). 0 ok. */
static int ensure_boot_protocol(int fd, int iface, const char *what) {
    for (int attempt = 1; attempt <= 4; ++attempt) {
        if (set_boot_protocol(fd, iface) != 0) { KLOG("SET_PROTOCOL %s try %d errno=%d\n", what, attempt, errno); sleep_ns(100000000ull); continue; }
        int p = get_protocol(fd, iface);
        if (p == 0 || p == -1) {          /* -1: device doesn't answer GET_PROTOCOL; trust the SET */
            if (attempt > 1) KLOG("SET_PROTOCOL %s: boot after %d tries\n", what, attempt);
            return 0;
        }
        KLOG("SET_PROTOCOL %s try %d: device still reports protocol %d\n", what, attempt, p);
        sleep_ns(100000000ull);
    }
    return -1;
}

/* Did a PS5 driver grab one of our interfaces again? Detach it and restore boot protocol. */
static int reclaim_ifaces(int fd, const HidBootLayout *l, const char *path) {
    int n = 0;
    int ifs[2] = { l->keyboard_iface, l->mouse_iface != l->keyboard_iface ? l->mouse_iface : -1 };
    for (int k = 0; k < 2; ++k) {
        int iface = ifs[k];
        if (iface < 0) continue;
        int q = iface;
        if (ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &q) != 0) continue;   /* no driver: still ours */
        q = iface;
        int rc = ioctl(fd, USB_IFACE_DRIVER_DETACH, &q);
        int prc = ensure_boot_protocol(fd, iface, iface == l->mouse_iface ? "mouse" : "kb");
        KLOG("RECLAIM %s iface=%d: a PS5 driver had attached again; detach rc=%d, boot protocol %s\n",
             path, iface, rc, prc == 0 ? "ok" : "FAILED");
        ++n;
    }
    return n;
}

/* ---------------------------------------------------------------- report sink */
typedef struct {
    int owner;               /* worker index */
    unsigned mouse_logged, kb_logged;
    int f6_was, f7_was, f8_was, f9_was, f10_was, f11_was, f12_was;
    KbmMouseFmt mfmt;        /* mice that don't send boot reports (issue #4) */
    int has_mouse;           /* this device also has a mouse interface */
    int kb_drop_logged;      /* non-boot keyboard reports ignored (issue #5) */
} KbmSinkCtx;

static int on_report(void *user, int kind, const uint8_t *buf, uint32_t len, uint64_t t_ns) {
    KbmSinkCtx *c = (KbmSinkCtx *)user;
    int ok, active = 0, captured = -1;
    uint8_t fixed[4];
    if (kind == KBM_KIND_KEYBOARD && kbm_keyboard_ignore(len, c->has_mouse)) {
        if (!c->kb_drop_logged) {
            c->kb_drop_logged = 1;
            KLOG("worker %d: ignoring %u-byte keyboard reports (not boot key reports; macro keys of a mouse?)\n", c->owner, (unsigned)len);
        }
        return 0;
    }
    if (kind != KBM_KIND_KEYBOARD) {
        int sw = 0;
        if (kbm_mouse_fix(&c->mfmt, buf, len, fixed, &sw)) { buf = fixed; len = sizeof(fixed); }
        if (sw) KLOG("worker %d: mouse reports read as %s\n", c->owner,
                     sw == KBM_MFMT_HID16 ? "16-bit X/Y (bytes 4-7)" : sw == KBM_MFMT_HID16B ? "16-bit X/Y (bytes 2-5)" : "boot X/Y again (bytes 1-2)");
    }
    char moved[64] = {0};
    pthread_mutex_lock(&g_lock);
    int layer_before = g_engine.layer;
    ok = kind == KBM_KIND_KEYBOARD ? kbm_keyboard(&g_engine, c->owner, buf, len)
                                   : kbm_mouse(&g_engine, c->owner, buf, len, t_ns);
    if (g_engine.layer != layer_before) {
        g_rt.layer = g_engine.layer;
        KLOG("MODE -> %s (mode key%s)\n", layer_name(g_engine.layer), g_engine.pointer_mode ? ", pointer mode on" : "");
        if (g_engine.auto_layer && g_engine.in_vehicle && g_gta6_class) {   /* on foot too: wheelchair (issue #2) */
            gta6_learn_layer(g_gta6_class, g_engine.layer);
            KLOG("GTA VI: vehicle class %08x -> %s (remembered)\n", (unsigned)g_gta6_class, layer_name(g_engine.layer));
        }
    }
    if (g_engine.ps_presses != g_ps_seen) {          /* PS key: game <-> PS5 menu (only if focus can't be read) */
        g_ps_seen = g_engine.ps_presses;
        if (g_rt.title[0] && g_focus_ok != 1) set_overlay_locked(!g_overlay, "PS key");
    }
    if (ok && g_injection_enabled && g_pending_evt_ns == 0) g_pending_evt_ns = t_ns;
    if (ok && g_engine.captured >= 0) {
        captured = g_engine.captured;
        g_engine.captured = -1;
        if (g_rt.capture_active) {
            if (kbm_key_reserved((uint8_t)captured)) {
                snprintf(g_rt.cap_result, sizeof(g_rt.cap_result), "reserved");
            } else {
                kbm_config_bind(&g_cfg, g_rt.cap_profile, g_rt.cap_action, g_rt.cap_slot,
                                (uint8_t)captured, moved, sizeof(moved));
                const char *nm = kbm_key_name((uint8_t)captured);
                snprintf(g_rt.cap_result, sizeof(g_rt.cap_result), "%s", nm ? nm : "?");
                config_changed(NULL);
            }
            g_rt.capture_active = 0;
        }
    }
    pthread_mutex_unlock(&g_lock);
    if (!ok) return -1;
    if (kind != KBM_KIND_KEYBOARD && g_raw_active && len >= 3)   /* owning mouse only (ok) */
        gta6_feed((int8_t)buf[1], (int8_t)buf[2], g_raw_sens, g_raw_yratio, g_raw_ads, g_raw_invy, g_raw_l2);
    g_last_input_ns = t_ns;
    if (captured >= 0) {
        const char *nm = kbm_key_name((uint8_t)captured);
        KLOG("capture -> %s%s%s\n", nm ? nm : "?", moved[0] ? " (moved from " : "", moved[0] ? moved : "");
    }

    if (kind == KBM_KIND_KEYBOARD) {
        ++g_win_kb;
        ++g_kb_since_take;
        int slots = 0, f6 = 0, f7 = 0, f8 = 0, f9 = 0, f10 = 0, f11 = 0, f12 = 0;
        for (int j = 2; j < 8; ++j) {
            if (buf[j]) ++slots;
            if (buf[j] == KBM_KEY_F6) f6 = 1;
            if (buf[j] == KBM_KEY_F7) f7 = 1;
            if (buf[j] == KBM_KEY_F8) f8 = 1;
            if (buf[j] == KBM_KEY_F9) f9 = 1;
            if (buf[j] == KBM_KEY_F10) f10 = 1;
            if (buf[j] == KBM_KEY_F11) f11 = 1;
            if (buf[j] == KBM_KEY_F12) f12 = 1;
        }
        active = (buf[0] != 0) || slots > 0;
        if (active && g_keyboard_activity++ == 0) KLOG("keyboard activity confirmed (keycodes not logged)\n");
        if (c->kb_logged < 12) { ++c->kb_logged; KLOG("kb sample #%u (take %d) len=%u modifiers_set=%d keys_down=%d\n", c->kb_logged, g_take_count, (unsigned)len, buf[0] != 0, slots); }
        if (f12 && !c->f12_was) {
            int shift = (buf[0] & 0x22) != 0;   /* left / right Shift */
            if (!KBM_DIAG_ONLY && !shift && f12_toggle_on()) {
                if (!g_activation_requested) {
                    pthread_mutex_lock(&g_lock);
                    g_standby = 0;
                    g_activation_requested = 1;
                    set_paused_locked(0, "F12");
                    refresh_status_locked();
                    pthread_mutex_unlock(&g_lock);
                    KLOG("F12 pressed: keyboard & mouse on (virtual controller requested)\n");
                } else {
                    pthread_mutex_lock(&g_lock);
                    set_paused_locked(!g_rt.paused, "F12");
                    pthread_mutex_unlock(&g_lock);
                }
            } else {
                g_stop_requested = 1;
                KLOG("%s pressed: stop requested\n", shift ? "Shift+F12" : "F12");
            }
        }
        if (f8 && !c->f8_was && !KBM_DIAG_ONLY && !g_activation_requested && g_mouse_activity) {
            g_standby = 0;
            g_activation_requested = 1;
            KLOG("F8 pressed: virtual controller activation requested\n");
        } else if (f8 && !c->f8_was && (g_activation_requested || KBM_DIAG_ONLY) && !g_retake_req) {
            g_retake_req = 1;   /* mouse or keyboard stuck? take both again */
            KLOG("F8 pressed: reconnecting keyboard and mouse\n");
            NOTIFY("%s", kbm_tr("Control Hub: reconectando teclado y mouse...", "Control Hub: reconnecting keyboard and mouse..."));
        }
        if (f10 && !c->f10_was && KBM_DIAG_ONLY && !g_diag_release_until) {
            g_diag_release_until = mono_ns() + 20000000000ull;
            KLOG("F10 (diag): RELEASE TEST — handing receiver to the PS5 for 20 s\n");
            NOTIFY("%s", kbm_tr("Control Hub diag: teclado/mouse devueltos a la PS5 por 20 s", "Control Hub diag: keyboard/mouse handed back to the PS5 for 20 s"));
        }
        if (f10 && !c->f10_was && !KBM_DIAG_ONLY) {
            int started = 0;
            pthread_mutex_lock(&g_lock);
            if (g_rt.vda && !g_engine.calib_active) {
                set_pointer_locked(0, "dead-zone finder");
                kbm_calib_start(&g_engine, mono_ns());
                started = 1;
            }
            pthread_mutex_unlock(&g_lock);
            if (started) {
                KLOG("F10: dead-zone finder started\n");
                NOTIFY("%s", kbm_tr("Control Hub: midiendo la zona muerta. La camara va a girar despacio: hace clic apenas empiece a moverse (Esc cancela)",
                                    "Control Hub: measuring the dead zone. The camera will turn slowly: click as soon as it starts moving (Esc cancels)"));
            }
        }
        if (f9 && !c->f9_was && !KBM_DIAG_ONLY) {
            pthread_mutex_lock(&g_lock);
            set_pointer_locked(!g_engine.pointer_mode, "F9");
            pthread_mutex_unlock(&g_lock);
        }
        if (f6 && !c->f6_was && !KBM_DIAG_ONLY) {   /* pause: hand the game to a real DualSense */
            pthread_mutex_lock(&g_lock);
            set_paused_locked(!g_rt.paused, "F6");
            pthread_mutex_unlock(&g_lock);
        }
        if (f7 && !c->f7_was && !KBM_DIAG_ONLY) {   /* GTA VI: stick mode for minigames */
            pthread_mutex_lock(&g_lock);
            if (!strcmp(g_rt.title, GTA6_TITLE_ID) || g_stick_mode) set_stick_locked(!g_stick_mode, "F7");
            pthread_mutex_unlock(&g_lock);
        }
        if (f11 && !c->f11_was && !KBM_DIAG_ONLY) {
            g_open_settings_req = 1;
            KLOG("F11 pressed: opening settings page in the PS5 browser\n");
        }
        c->f6_was = f6; c->f7_was = f7; c->f8_was = f8; c->f9_was = f9; c->f10_was = f10; c->f11_was = f11; c->f12_was = f12;
    } else {
        ++g_win_mouse;
        ++g_mouse_since_take;
        active = buf[0] != 0 || buf[1] != 0 || buf[2] != 0;
        if (active && g_mouse_activity++ == 0) KLOG("mouse activity confirmed\n");
        if (c->mouse_logged < 5) { ++c->mouse_logged; KLOG("mouse sample #%u (take %d) len=%u bytes=%02x %02x %02x %02x\n", c->mouse_logged, g_take_count, (unsigned)len, buf[0], buf[1], buf[2], len > 3 ? buf[3] : 0); }
    }
    if (!KBM_DIAG_ONLY && !g_activation_requested && g_keyboard_activity && g_mouse_activity) {
        pthread_mutex_lock(&g_lock);
        int autoa = g_cfg.auto_activate && !g_standby;
        pthread_mutex_unlock(&g_lock);
        if (autoa) {
            g_activation_requested = 1;
            KLOG("keyboard+mouse validated: auto-activating virtual DualSense (no F8 needed)\n");
        }
    }
    return active ? 1 : 0;
}

static void log_window(KbmUsbFs *u, const char *path, uint32_t pr, uint32_t pi, uint32_t pl, uint32_t pe, uint64_t now, int secs) {
    static const char *names[3] = {"?", "kb", "mouse"};
    for (int i = 0; i < u->n_ep; ++i) {
        KbmEp *e = &u->ep[i];
        KbmEpStats *s = &e->win;
        uint32_t n, p50, p95, p99, mx;
        kbm_samples_take(&e->gaps, &n, &p50, &p95, &p99, &mx);
        uint64_t age_ms = e->last_report_ns ? (now - e->last_report_ns) / 1000000ull : 0;
        KLOG("RATE%ds %s ep=0x%02x rep=%u act=%u rej=%u st[ok=%u can=%u stall=%u to=%u oth=%u/%d] "
             "start[ok=%u busy=%u err=%u/%d] gap_us p50=%u p95=%u max=%u last_ms=%llu total=%llu\n",
             secs, names[e->kind < 3 ? e->kind : 0], e->ep_addr, s->reports, s->active, s->rejected,
             s->st_ok, s->st_cancelled, s->st_stalled, s->st_timeout, s->st_other, s->last_other_status,
             s->start_ok, s->start_ebusy, s->start_err, s->last_start_errno,
             p50, p95, mx, (unsigned long long)age_ms, (unsigned long long)e->total_reports);
        memset(s, 0, sizeof(*s));
    }
    KLOG("IO%ds %s completions=%u bad_index=%u complete_err=%u/%d max_batch=%u poll[ready=%u idle=%u late=%u err=%u]\n",
         secs, path, u->completions, u->bad_index, u->complete_err, u->last_complete_errno,
         u->max_batch, pr, pi, pl, pe);
    u->completions = u->bad_index = u->complete_err = u->max_batch = 0;
}

/* ---------------------------------------------------------------- device worker */
static void *device_thread(void *arg) {
    KbmWorker *w = (KbmWorker *)arg;
    HidBootLayout *l = &w->layout;
    static KbmUsbFs usb[MAX_WORKERS];
    static KbmSinkCtx ctxs[MAX_WORKERS];
    KbmUsbFs *u = &usb[w->idx];
    KbmSinkCtx *ctxp = &ctxs[w->idx];
#define ctx (*ctxp)
    int fd = -1, have_fs = 0, sleep_mode = 0, release = 0;
    uint32_t pr = 0, pi = 0, pl = 0, pe = 0, spurious = 0;

    memset(&ctx, 0, sizeof(ctx));
    ctx.owner = w->idx;
    ctx.has_mouse = l->mouse_ep >= 0;
    kbm_mouse_fmt_init(&ctx.mfmt, w->vid, w->pid);
    if (ctx.mfmt.known || ctx.mfmt.mode == KBM_MFMT_HID16B)
        KLOG("worker %d: mouse sends 16-bit X/Y despite boot protocol (%04x:%04x, bytes %s)\n", w->idx, w->vid, w->pid,
             ctx.mfmt.mode == KBM_MFMT_HID16B ? "2-5" : "4-7");
    KLOG("worker %d %s %04x:%04x%s keyboard=%d/0x%x mouse=%d/0x%x\n", w->idx, w->path, w->vid, w->pid,
         (w->vid == KBM_LOGITECH_VID && w->pid == KBM_LOGITECH_PID) ? " (Logitech receiver)" : "",
         l->keyboard_iface, l->keyboard_ep & 0xff, l->mouse_iface, l->mouse_ep & 0xff);
    fd = open(w->path, O_RDWR);
    if (fd < 0) { KLOG("open %s errno=%d\n", w->path, errno); goto done; }
    if (l->keyboard_iface >= 0) {
        int iface = l->keyboard_iface;
        int rc = ioctl(fd, USB_IFACE_DRIVER_DETACH, &iface);
        KLOG("keyboard detach iface=%d rc=%d errno=%d\n", iface, rc, rc < 0 ? errno : 0);
    }
    if (l->mouse_iface >= 0 && l->mouse_iface != l->keyboard_iface) {
        int iface = l->mouse_iface;
        int rc = ioctl(fd, USB_IFACE_DRIVER_DETACH, &iface);
        KLOG("mouse detach iface=%d rc=%d errno=%d\n", iface, rc, rc < 0 ? errno : 0);
    }
    if (kbm_usbfs_init(u, fd, sys_ioctl, on_report, &ctx) != 0) { KLOG("FS_INIT errno=%d\n", errno); goto done; }
    have_fs = 1;
    if (l->keyboard_iface >= 0 && ensure_boot_protocol(fd, l->keyboard_iface, "kb") != 0) { KLOG("keyboard won't stay in boot protocol\n"); goto done; }
    if (l->mouse_iface >= 0 && ensure_boot_protocol(fd, l->mouse_iface, "mouse") != 0) { KLOG("mouse won't stay in boot protocol\n"); goto done; }
    {
        int a = l->keyboard_iface, b = l->mouse_iface;
        int kd = a >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &a) == 0;
        int md = b >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &b) == 0;
        ++g_take_count;
        KLOG("TAKE %d: PS5 driver after detach kb=%s mouse=%s; protocol kb=%d mouse=%d (0=boot)\n", g_take_count,
             kd ? "STILL-ATTACHED" : "none", md ? "STILL-ATTACHED" : "none",
             l->keyboard_iface >= 0 ? get_protocol(fd, l->keyboard_iface) : -2,
             l->mouse_iface >= 0 ? get_protocol(fd, l->mouse_iface) : -2);
        /* the PS5 sometimes re-attaches its own driver right after we detach
         * (seen on FW 5.02 when taking a device back): take it back at once */
        for (int k = 0; (kd || md) && k < 10; ++k) {
            sleep_ns(100000000ull);
            reclaim_ifaces(fd, l, w->path);
            a = l->keyboard_iface; b = l->mouse_iface;
            kd = a >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &a) == 0;
            md = b >= 0 && ioctl(fd, USB_IFACE_DRIVER_ACTIVE, &b) == 0;
            if (!kd && !md) KLOG("TAKE %d: PS5 driver gone after %d reclaim(s)\n", g_take_count, k + 1);
        }
        /* issue #7: the PS5's own "keyboard/mouse disconnected" notice is how a take looks */
        static int take_notified, stuck_notified;
        if ((kd || md) && !stuck_notified) {
            stuck_notified = 1;
            NOTIFY("%s", kbm_tr("Control Hub: la PS5 no suelta el teclado/mouse. Manda /data/ghostpad/gc_status.log en un reporte de GitHub",
                                "Control Hub: the PS5 won't let go of the keyboard/mouse. Send /data/ghostpad/gc_status.log in a GitHub issue"));
        } else if (!kd && !md && !take_notified && !KBM_DIAG_ONLY) {
            take_notified = 1;
            NOTIFY("%s", kbm_tr("Control Hub tomo el teclado y mouse (la PS5 avisa que se desconectaron: es normal)",
                                "Control Hub took the keyboard and mouse (the PS5 says they disconnected: that's normal)"));
        }
    }
    {
        int idx = 0;
        if (l->keyboard_ep >= 0 && kbm_usbfs_open_ep(u, idx++, (uint8_t)l->keyboard_ep, KBM_KIND_KEYBOARD) != 0) { KLOG("FS_OPEN kb errno=%d\n", errno); goto done; }
        if (l->mouse_ep >= 0 && kbm_usbfs_open_ep(u, idx++, (uint8_t)l->mouse_ep, KBM_KIND_MOUSE) != 0) { KLOG("FS_OPEN mouse errno=%d\n", errno); goto done; }
    }
    for (int i = 0; i < u->n_ep; ++i)
        if (kbm_usbfs_arm(u, i) < 0) { KLOG("initial arm %d errno=%d\n", i, errno); goto done; }
    KLOG("USB boot HID v" KBM_VERSION " ready: %s%s%s req=%u/%u%s\n", w->path,
         l->keyboard_ep >= 0 ? " keyboard" : "", l->mouse_ep >= 0 ? " mouse" : "",
         u->ep[0].req_len, u->n_ep > 1 ? u->ep[1].req_len : 0, KBM_DIAG_ONLY ? " [DIAG: no virtual pad]" : "");
    pthread_mutex_lock(&g_lock);
    g_rt.receiver = 1;
    refresh_status_locked();
    pthread_mutex_unlock(&g_lock);
    g_take_ns = mono_ns();
    g_kb_since_take = g_mouse_since_take = 0;
    g_mouse_hint_done = 0;

    uint64_t next_stats = mono_ns() + 5000000000ull, next_reclaim = mono_ns() + 2000000000ull;
    int reclaims = 0;
    while (g_running && !g_stop_requested && g_want_capture && !g_diag_release_until && !g_retake_req) {
        int p = 0;
        if (!sleep_mode) {
            struct pollfd pfd = { fd, POLLIN | POLLRDNORM | POLLOUT | POLLWRNORM, 0 };
            p = poll(&pfd, 1, KBM_POLL_MS);
            if (p > 0) ++pr; else if (p == 0) ++pi; else { ++pe; if (errno != EINTR) sleep_ns(1000000); }
        } else sleep_ns(1000000);
        uint64_t now = mono_ns();
        int rc = kbm_usbfs_service(u, now, 1);
        if (rc < 0) { KLOG("USB lost/fatal on %s errno=%d\n", w->path, errno); goto done; }
        if (p == 0 && rc > 0) pl += (uint32_t)rc;
        if (p > 0 && rc == 0 && ++spurious > 5000 && !sleep_mode) {
            sleep_mode = 1;
            KLOG("poll() spurious wakeups: falling back to 1 ms sleep\n");
        }
        if (now >= next_reclaim && reclaims < 10) {   /* cheap: two ioctls every 5 s */
            reclaims += reclaim_ifaces(fd, l, w->path);
            if (reclaims >= 10) KLOG("RECLAIM %s: 10 times this take, not checking any more\n", w->path);
            next_reclaim = now + 5000000000ull;
        }
        if (now >= next_stats) {
            int long_window = (now - g_start_ns) > 120000000000ull;
            log_window(u, w->path, pr, pi, pl, pe, now, long_window ? 60 : 5);
            pr = pi = pl = pe = spurious = 0;
            next_stats = now + (long_window ? 60000000000ull : 5000000000ull);
        }
    }
    pthread_mutex_lock(&g_lock);
    release = (!g_want_capture) || g_diag_release_until || (g_stop_requested && g_cfg.release_on_exit);
    pthread_mutex_unlock(&g_lock);
done:
    if (have_fs) kbm_usbfs_teardown(u);
    pthread_mutex_lock(&g_lock);
    kbm_disconnect(&g_engine, w->idx);       /* release every key/button of this device */
    g_rt.receiver = kbm_workers_busy_locked() > 1;   /* other keyboard/mouse devices still held? (this one is leaving) */
    if (g_rt.capture_active) { g_rt.capture_active = 0; snprintf(g_rt.cap_result, sizeof(g_rt.cap_result), "cancelled"); }
    refresh_status_locked();
    pthread_mutex_unlock(&g_lock);
    if (fd >= 0 && release) {
        int dummy = 0;
        int rc = ioctl(fd, USB_DEVICEENUMERATE, &dummy);
        g_released_ns = mono_ns();
        KLOG("RELEASE: USB_DEVICEENUMERATE on %s rc=%d errno=%d (PS5 should re-attach its keyboard/mouse drivers)\n",
             w->path, rc, rc < 0 ? errno : 0);
    }
    if (fd >= 0) close(fd);
    if (release && !g_stop_requested) {
        sleep_ns(3000000000ull);
        log_native_driver_state();
    }
    pthread_mutex_lock(&g_lock);
    w->active = 0;
    w->path[0] = '\0';
    pthread_mutex_unlock(&g_lock);
    KLOG("worker %d stopped (release=%d)\n", w->idx, release);
    return NULL;
#undef ctx
}

/* ---------------------------------------------------------------- Xbox controller worker */
/* Same USB_FS calls as Ghostcontrol's own Xbox slot (gc_main.c): one IN read at
 * a time with a 50 ms timeout, OUT for the GIP handshake/ACKs. */
static void *pad_thread(void *arg) {
    KbmWorker *w = (KbmWorker *)arg;
    const KbmPadLayout layout_copy = w->pad;    /* w->pad is cleared when this worker ends */
    const KbmPadLayout *L = &layout_copy;
    struct usb_fs_endpoint eps[2];
    struct usb_fs_init init;
    struct usb_fs_open op;
    uint8_t buf[64];
    void *bufs[1] = { buf };
    uint32_t lens[1] = { 64 };
    int fd = -1, inited = 0, in_open = 0, out_open = 0, streaming = 0;
    uint32_t logged = 0;
    KLOG("pad worker %d %s %04x:%04x %s\n", w->idx, w->path, w->vid, w->pid, kbm_pad_name(L->type));
    fd = open(w->path, O_RDWR);
    if (fd < 0) { KLOG("pad open %s errno=%d\n", w->path, errno); goto done; }
    { int i = L->iface; int rc = ioctl(fd, USB_IFACE_DRIVER_DETACH, &i); KLOG("pad detach iface=%d rc=%d\n", L->iface, rc); }
    sleep_ns(120000000ull);                      /* hub settle, as Ghostcontrol does */
    memset(eps, 0, sizeof(eps)); memset(&init, 0, sizeof(init));
    init.pEndpoints = eps; init.ep_index_max = 2;
    if (ioctl(fd, USB_FS_INIT, &init) != 0) { KLOG("pad FS_INIT errno=%d\n", errno); goto done; }
    inited = 1;
    memset(&op, 0, sizeof(op)); op.ep_index = 0; op.ep_no = (uint8_t)L->ep_in; op.max_bufsize = 64; op.max_frames = 1;
    if (ioctl(fd, USB_FS_OPEN, &op) != 0) { KLOG("pad IN 0x%02x errno=%d\n", L->ep_in & 0xff, errno); goto done; }
    in_open = 1;
    if (L->ep_out >= 0) {
        memset(&op, 0, sizeof(op)); op.ep_index = 1; op.ep_no = (uint8_t)L->ep_out; op.max_bufsize = 64; op.max_frames = 1;
        out_open = ioctl(fd, USB_FS_OPEN, &op) == 0;
    }
    KLOG("pad endpoints: in 0x%02x out 0x%02x (%s)\n", L->ep_in & 0xff, L->ep_out & 0xff, out_open ? "open" : "none");
    eps[0].ppBuffer = bufs; eps[0].pLength = lens; eps[0].nFrames = 1;
    eps[0].timeout = 50; eps[0].flags = USB_FS_FLAG_SINGLE_SHORT_OK | USB_FS_FLAG_MULTI_SHORT_OK;
    if (L->type == KBM_PAD_GIP) {
        if (!out_open) { KLOG("pad: GIP controller without an OUT endpoint, can't wake it up\n"); goto done; }
        xbox_gip_handshake(fd, eps);
        eps[0].ppBuffer = bufs; eps[0].pLength = lens; eps[0].nFrames = 1;   /* the handshake reused ep 0 */
        eps[0].timeout = 50; eps[0].flags = USB_FS_FLAG_SINGLE_SHORT_OK | USB_FS_FLAG_MULTI_SHORT_OK;
    }
    while (g_running && !g_stop_requested && !g_retake_req) {
        memset(buf, 0, sizeof(buf));
        lens[0] = 64; eps[0].aFrames = 0; eps[0].status = 0;
        struct usb_fs_start st; memset(&st, 0, sizeof(st)); st.ep_index = 0;
        if (ioctl(fd, USB_FS_START, &st) != 0) {
            if (errno == EBUSY) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); ioctl(fd, USB_FS_STOP, &sp); sleep_ns(5000000ull); continue; }
            KLOG("pad START errno=%d: controller gone\n", errno);
            break;
        }
        int ok = 0, gone = 0;
        for (int k = 0; k < 120; ++k) {          /* up to ~60 ms (the transfer itself times out at 50) */
            struct usb_fs_complete co; memset(&co, 0, sizeof(co)); co.ep_index = 0;
            if (ioctl(fd, USB_FS_COMPLETE, &co) == 0) { ok = 1; break; }
            if (errno == ENXIO || errno == ENOTTY || errno == ENODEV) { gone = 1; break; }
            if (errno != EBUSY) break;
            sleep_ns(500000ull);
        }
        if (gone) { KLOG("pad COMPLETE: controller gone\n"); break; }
        if (!ok) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); ioctl(fd, USB_FS_STOP, &sp); continue; }
        if (eps[0].status != 0 || eps[0].aFrames == 0 || lens[0] == 0) continue;   /* timeout: no change */
        uint32_t len = lens[0] > 64 ? 64 : lens[0];
        KbmPadState ns;
        int got = 0;
        pthread_mutex_lock(&g_lock);
        ns = g_pad;
        pthread_mutex_unlock(&g_lock);
        if (L->type == KBM_PAD_GIP) {
            ScePadData sp; memset(&sp, 0, sizeof(sp)); sp.quat.w = 1.0f;
            int r = xbox_handle_packet(fd, eps, buf, len, &sp);
            eps[0].ppBuffer = bufs; eps[0].pLength = lens;      /* (an ACK may have touched ep 1 only, but keep ep 0 ours) */
            if (r > 0 && buf[0] == 0x07) {                      /* Guide packet: only the PS button changes */
                ns.buttons = (ns.buttons & ~KBM_BTN_PS) | (sp.buttons & KBM_BTN_PS);
                ns.connected = 1; got = 1;
            } else if (r > 0) {
                ns.buttons = (sp.buttons & ~KBM_BTN_PS) | (ns.buttons & KBM_BTN_PS);
                ns.lx = sp.leftStick.x; ns.ly = sp.leftStick.y; ns.rx = sp.rightStick.x; ns.ry = sp.rightStick.y;
                ns.l2 = sp.analogButtons.l2; ns.r2 = sp.analogButtons.r2;
                ns.connected = 1; got = 1;
            }
        } else {
            got = kbm_pad_parse_x360(buf, len, &ns);
        }
        if (!got) continue;
        uint64_t now = mono_ns();
        int first = 0;
        pthread_mutex_lock(&g_lock);
        if (!KBM_DIAG_ONLY) { g_pad = ns; g_pad.connected = 1; }   /* diag: read only, never drive the virtual pad */
        ++g_pad_reports;
        if (!streaming) {
            streaming = first = 1;
            snprintf(g_rt.pad, sizeof(g_rt.pad), "%s", kbm_pad_name(L->type));
            refresh_status_locked();
        }
        int autoa = g_cfg.auto_activate && !g_standby;
        int ds_hint = first && !g_ds_hint_shown && !KBM_DIAG_ONLY;
        if (ds_hint) g_ds_hint_shown = 1;
        pthread_mutex_unlock(&g_lock);
        g_last_input_ns = now;
        if (first) {
            KLOG("%s controller streaming%s\n", kbm_pad_name(L->type), ds_hint ? " (DualSense off hint shown)" : "");
            if (ds_hint)
                NOTIFY2("Control Hub: mando %s conectado. Apaga tu DualSense (boton PS > Accesorios) para que el juego use este mando",
                        "Control Hub: %s controller connected. Turn your DualSense off (PS button > Accessories) so the game uses this one",
                        kbm_pad_name(L->type));
            else NOTIFY2("Control Hub: mando %s conectado", "Control Hub: %s controller connected", kbm_pad_name(L->type));
        }
        if (logged < 8) {
            ++logged;
            KLOG("pad sample #%u len=%u cmd=0x%02x buttons=0x%05x L=%u,%u R=%u,%u L2=%u R2=%u\n", logged, (unsigned)len, buf[0],
                 (unsigned)ns.buttons, ns.lx, ns.ly, ns.rx, ns.ry, ns.l2, ns.r2);
        }
        /* a real button press confirms it is a working controller: same gate as keyboard+mouse */
        if (ns.buttons && !KBM_DIAG_ONLY && !g_activation_requested && autoa) {
            g_activation_requested = 1;
            KLOG("%s controller button pressed: auto-activating virtual DualSense\n", kbm_pad_name(L->type));
        }
    }
done:
    if (in_open) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); sp.ep_index = 0; ioctl(fd, USB_FS_STOP, &sp);
                   struct usb_fs_close cl; memset(&cl, 0, sizeof(cl)); cl.ep_index = 0; ioctl(fd, USB_FS_CLOSE, &cl); }
    if (out_open) { struct usb_fs_close cl; memset(&cl, 0, sizeof(cl)); cl.ep_index = 1; ioctl(fd, USB_FS_CLOSE, &cl); }
    if (inited) { struct usb_fs_uninit un; memset(&un, 0, sizeof(un)); ioctl(fd, USB_FS_UNINIT, &un); }
    if (fd >= 0) close(fd);
    pthread_mutex_lock(&g_lock);
    memset(&g_pad, 0, sizeof(g_pad));            /* release every button of the controller */
    if (streaming) g_rt.pad[0] = 0;
    refresh_status_locked();
    w->active = 0;
    w->path[0] = '\0';
    w->pad.type = KBM_PAD_NONE;
    pthread_mutex_unlock(&g_lock);
    if (streaming && !g_stop_requested && !g_retake_req)
        NOTIFY2("Control Hub: mando %s desconectado", "Control Hub: %s controller disconnected", kbm_pad_name(L->type));
    KLOG("pad worker %d stopped (%u reports)\n", w->idx, (unsigned)g_pad_reports);
    return NULL;
}

/* ---------------------------------------------------------------- Logitech wheel */
/* One output report on the interrupt OUT endpoint (ep index 1). Only called between IN
 * transfers, so the completion is ours. 0 ok. */
static int wheel_out_raw(int fd, struct usb_fs_endpoint *eps, const uint8_t *b, uint32_t n) {
    uint8_t copy[64];
    if (n > sizeof(copy)) return -1;
    memcpy(copy, b, n);
    void *bufs[1] = { copy };
    uint32_t lens[1] = { n };
    eps[1].ppBuffer = bufs; eps[1].pLength = lens; eps[1].nFrames = 1;
    eps[1].timeout = 100; eps[1].flags = 0; eps[1].aFrames = 0; eps[1].status = 0;
    struct usb_fs_start st; memset(&st, 0, sizeof(st)); st.ep_index = 1;
    if (ioctl(fd, USB_FS_START, &st) != 0) return -1;
    for (int k = 0; k < 60; ++k) {
        struct usb_fs_complete co; memset(&co, 0, sizeof(co)); co.ep_index = 1;
        if (ioctl(fd, USB_FS_COMPLETE, &co) == 0) {
            if (co.ep_index != 1) continue;          /* a late IN completion: not ours */
            return eps[1].status == 0 ? 0 : -2;
        }
        if (errno != EBUSY) return -1;
        sleep_ns(2000000ull);
    }
    struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); sp.ep_index = 1; ioctl(fd, USB_FS_STOP, &sp);
    return -3;
}
/* Logitech classic command: [report id +] 7 bytes */
static int wheel_out(int fd, struct usb_fs_endpoint *eps, int report_id, const uint8_t cmd[7]) {
    uint8_t b[8];
    uint32_t n = 0;
    if (report_id) b[n++] = (uint8_t)report_id;
    memcpy(b + n, cmd, 7); n += 7;
    return wheel_out_raw(fd, eps, b, n);
}

/* Range + spring for this wheel's brand. Returns 0 when all were accepted. */
static int wheel_send_ffb(int fd, struct usb_fs_endpoint *eps, const KbmWheelId *id, int range, int spring) {
    int rc = 0;
    if (id->ffb == KBM_FFB_LOGI) {
        const int rid = id->mode == KBM_WHEEL_PS ? 0x30 : 0;   /* PS mode: classic commands behind report 0x30 */
        uint8_t c[7], sc[2][7];
        if (range > 0) { kbm_wheel_cmd_range(c, range); rc |= wheel_out(fd, eps, rid, c); }
        if (spring >= 0) {
            int n = kbm_wheel_cmd_spring(sc, spring);
            for (int k = 0; k < n; ++k) rc |= wheel_out(fd, eps, rid, sc[k]);
        }
    } else if (id->ffb == KBM_FFB_TM) {
        uint8_t c[KBM_TM_CMD_LEN], sc[2][KBM_TM_CMD_LEN];
        if (range > 0) { kbm_wheel_tm_range(c, range); rc |= wheel_out_raw(fd, eps, c, sizeof(c)); }
        if (spring >= 0) {
            kbm_wheel_tm_spring(sc, spring);
            rc |= wheel_out_raw(fd, eps, sc[0], sizeof(sc[0]));
            rc |= wheel_out_raw(fd, eps, sc[1], sizeof(sc[1]));
        }
    }
    return rc;
}

#ifndef USB_SHORT_XFER_OK
#define USB_SHORT_XFER_OK 0x0004   /* FreeBSD usbdi.h: a shorter reply is fine */
#endif
/* HID report descriptor of an interface, in hex, into the log (what a new wheel's reports mean). */
static void log_report_desc(int fd, int iface, const char *name) {
    uint8_t d[1024];
    struct usb_ctl_request req;
    memset(&req, 0, sizeof(req));
    req.ucr_data = d;
    req.ucr_flags = USB_SHORT_XFER_OK;
    req.ucr_request.bmRequestType = UT_READ_INTERFACE;
    req.ucr_request.bRequest = UR_GET_DESCRIPTOR;
    USETW(req.ucr_request.wValue, 0x2200);
    USETW(req.ucr_request.wIndex, (uint16_t)iface);
    USETW(req.ucr_request.wLength, sizeof(d));
    if (ioctl(fd, USB_DO_REQUEST, &req) != 0) { KLOG("%s: report descriptor not readable (errno=%d)\n", name, errno); return; }
    int n = req.ucr_actlen > 0 && req.ucr_actlen <= (int)sizeof(d) ? req.ucr_actlen : 0;
    KLOG("%s: report descriptor %d bytes\n", name, n);
    for (int off = 0; off < n; off += 48) {
        char hx[48 * 2 + 1];
        int m = n - off < 48 ? n - off : 48;
        for (int k = 0; k < m; ++k) snprintf(hx + k * 2, 3, "%02x", d[off + k]);
        KLOG("  rdesc+%03d %s\n", off, hx);
    }
}

static void log_hex(const char *what, unsigned idx, const uint8_t *b, uint32_t len) {
    char hx[64 * 2 + 1];
    for (uint32_t k = 0; k < len && k < 64; ++k) snprintf(hx + k * 2, 3, "%02x", b[k]);
    KLOG("%s #%u len=%u %s\n", what, idx, (unsigned)len, hx);
}

static void *wheel_thread(void *arg) {
    KbmWorker *w = (KbmWorker *)arg;
    const KbmPadLayout L = w->pad;
    const KbmWheelId id = w->wid;
    const char *name = kbm_wheel_name(&id);
    struct usb_fs_endpoint eps[2];
    struct usb_fs_init init;
    struct usb_fs_open op;
    uint8_t buf[64];
    void *bufs[1] = { buf };
    uint32_t lens[1] = { 64 };
    int fd = -1, inited = 0, in_open = 0, out_open = 0, streaming = 0, inverted = -1, give_back = 0;
    int sent_range = -1, sent_spring = -1, ffb_dead = 0, last_gear = -1, tm_opened = 0, last_axes = -1;
    uint32_t logged = 0, reports = 0, dropped = 0;
    uint64_t t_stream = 0;
    KLOG("wheel worker %d %s %04x:%04x %s\n", w->idx, w->path, w->vid, w->pid, name);
    fd = open(w->path, O_RDWR);
    if (fd < 0) { KLOG("wheel open %s errno=%d\n", w->path, errno); goto done; }
    { int i = L.iface; int rc = ioctl(fd, USB_IFACE_DRIVER_DETACH, &i); KLOG("wheel detach iface=%d rc=%d\n", L.iface, rc); }
    sleep_ns(120000000ull);
    if (id.mode != KBM_WHEEL_XINPUT) log_report_desc(fd, L.iface, name);
    memset(eps, 0, sizeof(eps)); memset(&init, 0, sizeof(init));
    init.pEndpoints = eps; init.ep_index_max = 2;
    if (ioctl(fd, USB_FS_INIT, &init) != 0) { KLOG("wheel FS_INIT errno=%d\n", errno); goto done; }
    inited = 1;
    memset(&op, 0, sizeof(op)); op.ep_index = 0; op.ep_no = (uint8_t)L.ep_in; op.max_bufsize = 64; op.max_frames = 1;
    if (ioctl(fd, USB_FS_OPEN, &op) != 0) { KLOG("wheel IN 0x%02x errno=%d\n", L.ep_in & 0xff, errno); goto done; }
    in_open = 1;
    if (L.ep_out >= 0) {
        memset(&op, 0, sizeof(op)); op.ep_index = 1; op.ep_no = (uint8_t)L.ep_out; op.max_bufsize = 64; op.max_frames = 1;
        out_open = ioctl(fd, USB_FS_OPEN, &op) == 0;
    }
    KLOG("wheel endpoints: in 0x%02x (bInterval %d, %d B) out 0x%02x (%s)\n", L.ep_in & 0xff, L.in_interval, L.in_maxpkt,
         L.ep_out & 0xff, out_open ? "open" : "none");

    /* "Driving Force" compat mode or G923 PS mode: switch to native; the wheel re-plugs with its native id.
     * The switch is undone by the wheel itself on its next USB reset / power cycle (lg4ff "revert mode"). */
    if (id.mode == KBM_WHEEL_COMPAT || id.mode == KBM_WHEEL_G923_PS) {
        uint8_t cmds[2][7]; int crid = 0;
        int n = kbm_wheel_cmd_native_switch(&id, cmds, &crid);
        if (KBM_DIAG_ONLY || !out_open || !n) {
            KLOG("wheel: %s needs a switch to native mode (%s): not done\n", name, KBM_DIAG_ONLY ? "diagnostics ELF" : "no OUT endpoint");
            goto done;
        }
        int rc = 0;
        for (int k = 0; k < n; ++k) rc |= wheel_out(fd, eps, crid, cmds[k]);
        ++g_wheel_switch_tries;
        KLOG("wheel: switch to native mode sent (rc=%d, try %d); waiting for it to re-plug\n", rc, g_wheel_switch_tries);
        if (g_wheel_switch_tries >= 3) {
            g_wheel_switch_block_until = mono_ns() + 60000000000ull;
            g_wheel_switch_tries = 0;
            KLOG("wheel: it kept coming back in the same mode; leaving it alone for 60 s. Try the PS4 position of the switch\n");
        }
        sleep_ns(1500000000ull);
        goto done;
    }
    g_wheel_switch_tries = 0;

    eps[0].ppBuffer = bufs; eps[0].pLength = lens; eps[0].nFrames = 1;
    eps[0].timeout = 50; eps[0].flags = USB_FS_FLAG_SINGLE_SHORT_OK | USB_FS_FLAG_MULTI_SHORT_OK;

    /* A wheel we can't read yet: record what it sends for 30 s, then hand it back to the PS5. */
    if (id.mode == KBM_WHEEL_CAPTURE) {
        uint32_t key = (uint32_t)w->vid << 16 | w->pid;
        for (int i = 0; i < 8; ++i) if (!g_wheel_captured[i]) { g_wheel_captured[i] = key; break; }
        give_back = 1;
        NOTIFY2("Control Hub: volante nuevo (%s): grabando 30 s. Gira a tope a cada lado, pisa cada pedal y aprieta botones",
                "Control Hub: new wheel (%s): recording for 30 s. Turn fully each way, press each pedal and some buttons", name);
        KLOG("wheel CAPTURE %04x:%04x %s: recording 30 s, then handing it back\n", w->vid, w->pid, name);
        uint8_t last[64]; uint32_t last_len = 0; uint64_t last_t = 0, end = mono_ns() + 30000000000ull;
        unsigned n_logged = 0;
        while (mono_ns() < end && n_logged < 80 && g_running && !g_stop_requested) {
            lens[0] = 64; eps[0].aFrames = 0; eps[0].status = 0;
            struct usb_fs_start st; memset(&st, 0, sizeof(st)); st.ep_index = 0;
            if (ioctl(fd, USB_FS_START, &st) != 0) { sleep_ns(10000000ull); continue; }
            int ok = 0;
            for (int k = 0; k < 120; ++k) {
                struct usb_fs_complete co; memset(&co, 0, sizeof(co)); co.ep_index = 0;
                if (ioctl(fd, USB_FS_COMPLETE, &co) == 0) { ok = 1; break; }
                if (errno != EBUSY) break;
                sleep_ns(500000ull);
            }
            if (!ok) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); ioctl(fd, USB_FS_STOP, &sp); continue; }
            if (eps[0].status || !eps[0].aFrames || !lens[0]) continue;
            uint32_t len = lens[0] > 64 ? 64 : lens[0];
            uint64_t now = mono_ns();
            if ((len != last_len || memcmp(buf, last, len)) && (n_logged < 3 || now - last_t > 150000000ull)) {
                log_hex("wheel capture", ++n_logged, buf, len);
                memcpy(last, buf, len); last_len = len; last_t = now;
            }
        }
        KLOG("wheel CAPTURE done: %u reports logged. Send /data/ghostpad/gc_status.log\n", n_logged);
        NOTIFY2("Control Hub: listo (%s). Manda /data/ghostpad/gc_status.log", "Control Hub: done (%s). Send /data/ghostpad/gc_status.log", name);
        goto done;
    }

    while (g_running && !g_stop_requested && !g_retake_req) {
        /* settings / vehicle changed: range and spring (between IN transfers) */
        pthread_mutex_lock(&g_lock);
        KbmWheelCfg wc = { g_cfg.wheel_car, g_cfg.wheel_bike, g_cfg.wheel_air, g_cfg.wheel_adz, g_cfg.wheel_pedal_adz, g_cfg.wheel_reverse };
        int ffb = g_cfg.wheel_ffb, spring = g_cfg.wheel_spring;
        int layer = g_engine.layer, has_layers = g_engine.map.has_layers;
        int axes_on = !(has_layers && g_engine.layer == KBM_LAYER_FOOT);
        pthread_mutex_unlock(&g_lock);
        if (axes_on != last_axes) {   /* GTA on foot: steering and pedals rest, buttons still pass */
            KLOG("wheel: steering + pedals %s (%s)\n", axes_on ? "on" : "off, buttons only",
                 has_layers ? layer_name(layer) : "profile without vehicle modes");
            last_axes = axes_on;
        }
        int can_ffb = id.ffb != KBM_FFB_NONE && out_open && !ffb_dead && !KBM_DIAG_ONLY;
        if (can_ffb && id.ffb == KBM_FFB_TM && !tm_opened) {   /* T300: takes forces only once "opened" */
            uint8_t c[KBM_TM_CMD_LEN];
            kbm_wheel_tm_open(c, 1); int rc = wheel_out_raw(fd, eps, c, sizeof(c));
            kbm_wheel_tm_gain(c, 100); rc |= wheel_out_raw(fd, eps, c, sizeof(c));
            KLOG("wheel: Thrustmaster open + gain 100%% (rc=%d)\n", rc);
            tm_opened = 1;
        }
        int want_range = kbm_wheel_degrees(&wc, layer);
        if (want_range > id.max_deg) want_range = id.max_deg;
        if (!ffb) want_range = id.max_deg;
        int want_spring = ffb ? spring : 0;
        if (can_ffb && (want_range != sent_range || want_spring != sent_spring)) {
            int rc = wheel_send_ffb(fd, eps, &id, want_range != sent_range ? want_range : 0,
                                    want_spring != sent_spring ? want_spring : -1);
            KLOG("wheel: range %d deg, centering spring %d%%%s (rc=%d)\n", want_range, want_spring,
                 id.ffb == KBM_FFB_LOGI && id.mode == KBM_WHEEL_PS ? " [PS mode, report 0x30]" : id.ffb == KBM_FFB_TM ? " [Thrustmaster 0x60]" : "", rc);
            if (rc && sent_range < 0) { ffb_dead = 1; KLOG("wheel: commands not accepted, steering uses %d degrees, no spring\n", id.max_deg); }
            else { sent_range = want_range; sent_spring = want_spring; }
        }
        memset(buf, 0, sizeof(buf));
        lens[0] = 64; eps[0].aFrames = 0; eps[0].status = 0;
        eps[0].ppBuffer = bufs; eps[0].pLength = lens;
        struct usb_fs_start st; memset(&st, 0, sizeof(st)); st.ep_index = 0;
        if (ioctl(fd, USB_FS_START, &st) != 0) {
            if (errno == EBUSY) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); ioctl(fd, USB_FS_STOP, &sp); sleep_ns(5000000ull); continue; }
            KLOG("wheel START errno=%d: wheel gone after %llu s streaming (%u reports)\n", errno,
                 t_stream ? (unsigned long long)((mono_ns() - t_stream) / 1000000000ull) : 0ull, (unsigned)reports);
            break;
        }
        int ok = 0, gone = 0;
        for (int k = 0; k < 120; ++k) {
            struct usb_fs_complete co; memset(&co, 0, sizeof(co)); co.ep_index = 0;
            if (ioctl(fd, USB_FS_COMPLETE, &co) == 0) { if (co.ep_index != 0) continue; ok = 1; break; }
            if (errno == ENXIO || errno == ENOTTY || errno == ENODEV) { gone = 1; break; }
            if (errno != EBUSY) break;
            sleep_ns(500000ull);
        }
        if (gone) {
            KLOG("wheel COMPLETE: wheel gone after %llu s streaming (%u reports)\n",
                 t_stream ? (unsigned long long)((mono_ns() - t_stream) / 1000000000ull) : 0ull, (unsigned)reports);
            break;
        }
        if (!ok) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); ioctl(fd, USB_FS_STOP, &sp); continue; }
        if (eps[0].status != 0 || eps[0].aFrames == 0 || lens[0] == 0) continue;
        uint32_t len = lens[0] > 64 ? 64 : lens[0];
        if (logged < 6) log_hex("wheel report", ++logged, buf, len);   /* checks the layout on a new wheel */
        if (inverted < 0) {
            inverted = kbm_wheel_guess_inverted(id.mode, buf, len);
            KLOG("wheel: pedals %s at rest\n", inverted ? "read max (inverted)" : "read 0");
        }
        KbmWheelRaw raw;
        if (!kbm_wheel_parse(id.mode, buf, len, inverted, &raw)) {   /* another report id or length */
            if (++dropped <= 3) log_hex("wheel report not read", dropped, buf, len);
            pthread_mutex_lock(&g_lock); ++g_wdiag.dropped; pthread_mutex_unlock(&g_lock);
            continue;
        }
        ++reports;
        KbmPadState ns;
        int hw = sent_range > 0 && !ffb_dead ? sent_range : id.max_deg;
        kbm_wheel_shape(&raw, &wc, layer, hw, axes_on, &ns);
        if (raw.gear != last_gear) {
            if (last_gear >= 0 || raw.gear) KLOG("wheel: gear %c\n", raw.gear == 7 ? 'R' : raw.gear ? (char)('0' + raw.gear) : 'N');
            last_gear = raw.gear;
        }
        uint64_t now = mono_ns();
        int first = 0;
        pthread_mutex_lock(&g_lock);
        if (!KBM_DIAG_ONLY) g_pad = ns;
        ++g_pad_reports;
        g_rt.wheel = 1;
        g_rt.wheel_ffb = can_ffb;
        g_rt.wheel_max = id.max_deg;
        g_rt.wheel_lock = kbm_wheel_degrees(&wc, layer) < hw ? kbm_wheel_degrees(&wc, layer) : hw;
        g_rt.wheel_hw = sent_range > 0 && !ffb_dead ? sent_range : 0;
        g_rt.wheel_angle = (int)(((int)raw.steer - 32768) * (long)hw / 65536);
        g_rt.wheel_gas = raw.gas * 100 / 65535; g_rt.wheel_brake = raw.brake * 100 / 65535; g_rt.wheel_clutch = raw.clutch * 100 / 65535;
        g_rt.wheel_gear = raw.gear;
        {   /* WHEEL line (the injector prints and resets it) */
            int ang = g_rt.wheel_angle;
            if (!g_wdiag.reports) g_wdiag.steer_min = g_wdiag.steer_max = ang;
            else { if (ang < g_wdiag.steer_min) g_wdiag.steer_min = ang; if (ang > g_wdiag.steer_max) g_wdiag.steer_max = ang; }
            ++g_wdiag.reports;
            if (g_rt.wheel_gas > g_wdiag.gas_max) g_wdiag.gas_max = g_rt.wheel_gas;
            if (g_rt.wheel_brake > g_wdiag.brake_max) g_wdiag.brake_max = g_rt.wheel_brake;
            if (g_rt.wheel_clutch > g_wdiag.clutch_max) g_wdiag.clutch_max = g_rt.wheel_clutch;
            g_wdiag.buttons |= raw.buttons;
        }
        if (!streaming) {
            streaming = first = 1;
            t_stream = now;
            snprintf(g_rt.pad, sizeof(g_rt.pad), "%s", name);
            refresh_status_locked();
        }
        int autoa = g_cfg.auto_activate && !g_standby;
        int ds_hint = first && !g_ds_hint_shown && !KBM_DIAG_ONLY;
        if (ds_hint) g_ds_hint_shown = 1;
        pthread_mutex_unlock(&g_lock);
        g_last_input_ns = now;
        if (first) {
            KLOG("%s streaming%s\n", name, ds_hint ? " (DualSense off hint shown)" : "");
            if (ds_hint)
                NOTIFY2("Control Hub: volante %s conectado. Apaga tu DualSense (boton PS > Accesorios) para que el juego use el volante",
                        "Control Hub: %s wheel connected. Turn your DualSense off (PS button > Accessories) so the game uses the wheel", name);
            else NOTIFY2("Control Hub: volante %s conectado", "Control Hub: %s wheel connected", name);
        }
        if (raw.buttons && !KBM_DIAG_ONLY && !g_activation_requested && autoa) {
            g_activation_requested = 1;
            KLOG("%s button pressed: auto-activating virtual DualSense\n", name);
        }
    }
    /* leaving (F12, retake, unplugged): full range and the default spring back */
    if (out_open && sent_range >= 0 && !ffb_dead && !KBM_DIAG_ONLY) {
        int rc = wheel_send_ffb(fd, eps, &id, id.max_deg, 40);
        if (id.ffb == KBM_FFB_TM) { uint8_t c[KBM_TM_CMD_LEN]; kbm_wheel_tm_open(c, 0); rc |= wheel_out_raw(fd, eps, c, sizeof(c)); }
        KLOG("wheel: range %d, spring back to default (rc=%d)\n", id.max_deg, rc);
    }
done:
    if (in_open) { struct usb_fs_stop sp; memset(&sp, 0, sizeof(sp)); sp.ep_index = 0; ioctl(fd, USB_FS_STOP, &sp);
                   struct usb_fs_close cl; memset(&cl, 0, sizeof(cl)); cl.ep_index = 0; ioctl(fd, USB_FS_CLOSE, &cl); }
    if (out_open) { struct usb_fs_close cl; memset(&cl, 0, sizeof(cl)); cl.ep_index = 1; ioctl(fd, USB_FS_CLOSE, &cl); }
    if (inited) { struct usb_fs_uninit un; memset(&un, 0, sizeof(un)); ioctl(fd, USB_FS_UNINIT, &un); }
    if (fd >= 0 && give_back) {   /* recorded wheel: the PS5 gets it back */
        int dummy = 0, rc = ioctl(fd, USB_DEVICEENUMERATE, &dummy);
        KLOG("wheel: handed back to the PS5 (USB_DEVICEENUMERATE rc=%d)\n", rc);
    }
    if (fd >= 0) close(fd);
    pthread_mutex_lock(&g_lock);
    memset(&g_pad, 0, sizeof(g_pad));
    if (streaming) { g_rt.pad[0] = 0; g_rt.wheel = 0; }
    refresh_status_locked();
    w->active = 0;
    w->path[0] = '\0';
    w->pad.type = KBM_PAD_NONE;
    pthread_mutex_unlock(&g_lock);
    if (streaming && !g_stop_requested && !g_retake_req)
        NOTIFY2("Control Hub: volante %s desconectado", "Control Hub: %s wheel disconnected", name);
    KLOG("wheel worker %d stopped (%u reports)\n", w->idx, (unsigned)reports);
    return NULL;
}

static void *scanner_thread(void *unused) {
    (void)unused;
    while (g_running && !g_stop_requested) {
        uint64_t now = mono_ns();
        if (g_diag_release_until && now >= g_diag_release_until) {
            pthread_mutex_lock(&g_lock);
            int busy = workers_busy_locked();
            pthread_mutex_unlock(&g_lock);
            if (!busy) {
                g_diag_release_until = 0;
                KLOG("F10 (diag): RETAKE — detaching PS5 drivers again\n");
                NOTIFY("%s", kbm_tr("Control Hub diag: retomando teclado/mouse", "Control Hub diag: taking keyboard/mouse back"));
            }
        }
        if (g_retake_req) {                      /* F8 / web UI: wait until every worker let go */
            pthread_mutex_lock(&g_lock);
            int busy = workers_busy_locked();
            pthread_mutex_unlock(&g_lock);
            if (busy) { sleep_ns(100000000ull); continue; }
            g_retake_req = 0;
            KLOG("reconnect: devices dropped, taking them again\n");
            sleep_ns(300000000ull);
        }
        /* mouse silent while the keyboard is busy: tell the player how to fix it (once per take) */
        if (!g_mouse_hint_done && g_take_ns && now - g_take_ns > 20000000000ull && g_kb_since_take >= 40 && g_mouse_since_take == 0) {
            pthread_mutex_lock(&g_lock);
            int mouse_held = 0;
            for (int i = 0; i < MAX_WORKERS; ++i) mouse_held |= g_workers[i].active && g_workers[i].layout.mouse_ep >= 0;
            pthread_mutex_unlock(&g_lock);
            if (mouse_held) {
                g_mouse_hint_done = 1;
                KLOG("mouse silent since take %d (%u keyboard reports, 0 mouse reports)\n", g_take_count, (unsigned)g_kb_since_take);
                NOTIFY("%s", kbm_tr("Control Hub: el mouse no manda nada. Si no responde, apreta F8 para reconectar",
                                    "Control Hub: no mouse input. If it isn't responding, press F8 to reconnect"));
            }
        }
        /* which roles are already covered, which devices are already in use */
        pthread_mutex_lock(&g_lock);
        int can = g_want_capture && !g_diag_release_until;
        if (g_released_ns && now - g_released_ns < KBM_RETAKE_SETTLE_NS) can = 0;   /* let the PS5 finish re-attaching first */
        int have_kb = 0, have_mouse = 0, have_pad = 0, free_slot = -1;
        char used[MAX_WORKERS][32];
        for (int i = 0; i < MAX_WORKERS; ++i) {
            used[i][0] = 0;
            if (g_workers[i].active) {
                have_kb |= g_workers[i].layout.keyboard_ep >= 0;
                have_mouse |= g_workers[i].layout.mouse_ep >= 0;
                have_pad |= g_workers[i].pad.type != KBM_PAD_NONE;
                snprintf(used[i], sizeof(used[i]), "%s", g_workers[i].path);
            } else if (free_slot < 0) free_slot = i;
        }
        pthread_mutex_unlock(&g_lock);
        /* Take every keyboard/mouse device (up to 3): a gaming keyboard may also
         * offer a mouse interface and a gaming mouse a keyboard one, so "roles"
         * can't be decided from the descriptors. The engine lets whichever
         * device is being used drive the keyboard / the mouse. */
        int n_kbm = 0;
        pthread_mutex_lock(&g_lock);
        n_kbm = kbm_workers_busy_locked();
        pthread_mutex_unlock(&g_lock);
        can = can && n_kbm < KBM_MAX_KBM_WORKERS;
        (void)have_kb; (void)have_mouse;
        int want_pad = !have_pad && !g_diag_release_until; /* the Xbox controller doesn't care about native games */
        for (int bus = KBM_BUS_MIN; free_slot >= 0 && (can || want_pad) && bus <= KBM_BUS_MAX; bus++) {
            for (int dev = KBM_DEV_MIN; free_slot >= 0 && (can || want_pad) && dev <= KBM_DEV_MAX; dev++) {
                char path[32];
                HidBootLayout layout;
                KbmPadLayout pad;
                uint16_t vid = 0, pid = 0;
                snprintf(path, sizeof(path), "/dev/ugen%d.%d", bus, dev);
                int in_use = 0;
                for (int i = 0; i < MAX_WORKERS; ++i) in_use |= !strcmp(used[i], path);
                KbmWheelId wid;
                memset(&wid, 0, sizeof(wid));
                g_probe_wid = &wid;
                int found = in_use ? 0 : probe_device(path, &layout, &pad, &vid, &pid);
                g_probe_wid = NULL;
                if ((found & PROBE_PAD) && want_pad) {
                    KLOG("matched USB %04x:%04x at %s: %s (iface %d, in 0x%02x, out 0x%02x)\n", vid, pid, path,
                         pad.type == KBM_PAD_WHEEL ? kbm_wheel_name(&wid) : kbm_pad_name(pad.type), pad.iface, pad.ep_in & 0xff, pad.ep_out & 0xff);
                    pthread_mutex_lock(&g_lock);
                    KbmWorker *w = &g_workers[free_slot];
                    memset(w, 0, sizeof(*w));
                    w->idx = free_slot;
                    w->layout.keyboard_iface = w->layout.keyboard_ep = w->layout.mouse_iface = w->layout.mouse_ep = -1;
                    w->pad = pad;
                    w->wid = wid;
                    w->vid = vid; w->pid = pid;
                    snprintf(w->path, sizeof(w->path), "%s", path);
                    w->active = 1;
                    pthread_mutex_unlock(&g_lock);
                    pthread_t tid;
                    if (pthread_create(&tid, NULL, pad.type == KBM_PAD_WHEEL ? wheel_thread : pad_thread, w) == 0) pthread_detach(tid);
                    else { pthread_mutex_lock(&g_lock); w->active = 0; w->pad.type = KBM_PAD_NONE; pthread_mutex_unlock(&g_lock); }
                    free_slot = -1;   /* one new device per pass */
                    continue;
                }
                if (!can || !(found & PROBE_BOOT)) continue;
                if (layout.keyboard_ep < 0 && layout.mouse_ep < 0) continue;
                KLOG("matched USB %04x:%04x at %s:%s%s\n", vid, pid, path,
                     layout.keyboard_ep >= 0 ? " keyboard" : "", layout.mouse_ep >= 0 ? " mouse" : "");
                pthread_mutex_lock(&g_lock);
                KbmWorker *w = &g_workers[free_slot];
                w->idx = free_slot;
                w->layout = layout;
                memset(&w->pad, 0, sizeof(w->pad));
                w->pad.type = KBM_PAD_NONE; w->pad.iface = w->pad.ep_in = w->pad.ep_out = -1;
                w->vid = vid; w->pid = pid;
                snprintf(w->path, sizeof(w->path), "%s", path);
                w->active = 1;
                pthread_mutex_unlock(&g_lock);
                pthread_t tid;
                if (pthread_create(&tid, NULL, device_thread, w) == 0) pthread_detach(tid);
                else { pthread_mutex_lock(&g_lock); w->active = 0; pthread_mutex_unlock(&g_lock); }
                can = 0; free_slot = -1;   /* one new device per pass; the next pass looks for what's still missing */
            }
        }
        sleep_ns(1000000000ull);
    }
    return NULL;
}

#if KBM_DIAG_ONLY
/* ---------------------------------------------------------------- media remote probe (diag only) */
/* Can a payload read the PS5 Media Remote? Read-only: opens pad ports for the
 * foreground / system users with every likely port type except the DualSense
 * ones (those are only looked up, never opened), logs what each one
 * is, then for 60 s logs any change in what they report while the player
 * presses the remote's buttons. Never creates a controller, never pairs or
 * unpairs anything; every handle it opened is closed at the end. */
extern int32_t scePadOpen(int32_t userId, int32_t type, int32_t index, const void *param);
extern int32_t scePadClose(int32_t handle);
extern int32_t scePadGetHandle(int32_t userId, int32_t type, int32_t index);
extern int32_t scePadReadState(int32_t handle, void *data);
extern int32_t scePadGetControllerInformation(int32_t handle, void *info);
extern int32_t sceUserServiceGetForegroundUser(int32_t *userId);

#define RP_MAX 16
static void rp_hex(char *out, const uint8_t *p, size_t n) {
    for (size_t i = 0; i < n; ++i) snprintf(out + i * 2, 3, "%02x", p[i]);
}
static void *remote_probe_thread(void *unused) {
    (void)unused;
    struct { int32_t h, user, type, ours; uint8_t last[64]; int seen; } hs[RP_MAX];
    int nh = 0;
    for (int i = 0; i < 80 && g_running && !g_stop_requested; ++i) sleep_ns(100000000ull);   /* let startup settle (8 s) */
    if (!g_running || g_stop_requested) return NULL;
    int32_t fg = -1;
    int frc = sceUserServiceGetForegroundUser(&fg);
    KLOG("REMOTE probe: foreground user rc=0x%x id=0x%x\n", (unsigned)frc, (unsigned)fg);
    const int32_t users[3] = { fg, 0xFF /* system */, 0xFE /* everyone */ };
    static const int32_t types[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 16, 32, 64 };
    for (int u = 0; u < 3; ++u) {
        if (users[u] < 0 || (u > 0 && users[u] == fg)) continue;
        for (size_t t = 0; t < sizeof(types) / sizeof(types[0]); ++t) {
            int32_t gh = scePadGetHandle(users[u], types[t], 0);
            /* never open the standard (DualSense) or virtual-DualSense ports: only look them up */
            int32_t oh = (types[t] == 0 || types[t] == 3) ? -1 : scePadOpen(users[u], types[t], 0, NULL);
            uint8_t info[64] __attribute__((aligned(16)));
            char hex[130] = "";
            int irc = 0;
            int32_t h = oh >= 0 ? oh : gh;
            if (h >= 0) {
                memset(info, 0, sizeof(info));
                irc = scePadGetControllerInformation(h, info);
                rp_hex(hex, info, 32);
            }
            if (gh >= 0 || oh >= 0 || types[t] == 0 || types[t] == 16)
                KLOG("REMOTE port user=0x%x type=%d get=0x%x open=0x%x info_rc=0x%x info=%s\n", (unsigned)users[u], (int)types[t],
                     (unsigned)gh, (unsigned)oh, (unsigned)irc, hex);
            if (h >= 0 && nh < RP_MAX) {
                hs[nh].h = h; hs[nh].user = users[u]; hs[nh].type = types[t]; hs[nh].ours = oh >= 0; hs[nh].seen = 0;
                memset(hs[nh].last, 0, sizeof(hs[nh].last));
                ++nh;
            }
        }
    }
    KLOG("REMOTE probe: %d port(s) to watch. Press every Media Remote button now (60 s)\n", nh);
    NOTIFY("%s", kbm_tr("Control Hub diag: apreta cada boton del control remoto (60 s). No toques el mando",
                        "Control Hub diag: press every Media Remote button (60 s). Don't touch the controller"));
    int lines = 0;
    uint64_t end = mono_ns() + 60000000000ull;
    while (nh && g_running && !g_stop_requested && mono_ns() < end && lines < 400) {
        for (int i = 0; i < nh; ++i) {
            ScePadData d;
            uint8_t raw[256] __attribute__((aligned(16)));
            memset(raw, 0, sizeof(raw));
            int rc = scePadReadState(hs[i].h, raw);
            memcpy(&d, raw, sizeof(d));
            /* compare what a button press can change: buttons, sticks, triggers, connected, ext, unknown */
            uint8_t cur[64];
            memset(cur, 0, sizeof(cur));
            memcpy(cur, &d.buttons, 4);
            cur[4] = d.leftStick.x; cur[5] = d.leftStick.y; cur[6] = d.rightStick.x; cur[7] = d.rightStick.y;
            cur[8] = d.analogButtons.l2; cur[9] = d.analogButtons.r2; cur[10] = d.connected;
            memcpy(cur + 11, d.ext, 16);
            memcpy(cur + 27, d.unknown, 15);
            memcpy(cur + 42, &rc, 4);
            if (hs[i].seen && !memcmp(cur, hs[i].last, sizeof(cur))) continue;
            hs[i].seen = 1;
            memcpy(hs[i].last, cur, sizeof(cur));
            char ext[40], unk[40];
            rp_hex(ext, d.ext, 16); rp_hex(unk, d.unknown, 15);
            KLOG("REMOTE read user=0x%x type=%d rc=0x%x conn=%u buttons=0x%08x L=%u,%u R=%u,%u L2=%u R2=%u ext=%s unk=%s\n",
                 (unsigned)hs[i].user, (int)hs[i].type, (unsigned)rc, d.connected, (unsigned)d.buttons,
                 d.leftStick.x, d.leftStick.y, d.rightStick.x, d.rightStick.y, d.analogButtons.l2, d.analogButtons.r2, ext, unk);
            ++lines;
        }
        sleep_ns(30000000ull);
    }
    for (int i = 0; i < nh; ++i) if (hs[i].ours) scePadClose(hs[i].h);
    KLOG("REMOTE probe done (%d change lines)\n", lines);
    NOTIFY("%s", kbm_tr("Control Hub diag: prueba del control remoto terminada", "Control Hub diag: Media Remote test finished"));
    return NULL;
}
#endif

/* ---------------------------------------------------------------- game watcher */
static void read_title(char *out, size_t n, int *app_id_out) {
    out[0] = 0;
    int app = sceSystemServiceGetAppIdOfRunningBigApp();
    *app_id_out = app;
    if (app <= 0) return;   /* no game (home screen / system app) */
    char tid[64];
    memset(tid, 0, sizeof(tid));
    int rc = sceSystemServiceGetAppTitleId(app, tid);
    tid[sizeof(tid) - 1] = 0;
    if (rc == 0 && kbm_valid_title_id(tid)) snprintf(out, n, "%s", tid);
}

static void update_ip(void) {
    struct ifaddrs *ifa = NULL, *i;
    if (getifaddrs(&ifa) != 0) return;
    for (i = ifa; i; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET) continue;
        struct sockaddr_in *s = (struct sockaddr_in *)i->ifa_addr;
        uint32_t a = ntohl(s->sin_addr.s_addr);
        if ((a >> 24) == 127) continue;
        char txt[48];
        if (!inet_ntop(AF_INET, &s->sin_addr, txt, sizeof(txt))) continue;
        pthread_mutex_lock(&g_lock);
        snprintf(g_rt.ip, sizeof(g_rt.ip), "%s", txt);
        pthread_mutex_unlock(&g_lock);
        break;
    }
    freeifaddrs(ifa);
}

static void *watch_thread(void *unused) {
    (void)unused;
    char last[12] = "";
    int first = 1, last_app = -2, last_layer = -1, empty_reads = 0;
    uint64_t launcher_seen_ns = 0, open_browser_at = 0;
    unsigned tick = 0;
    while (g_running && !g_stop_requested) {
        char tid[12];
        int app = 0;
        read_title(tid, sizeof(tid), &app);
        /* A game can read as "no game" for a moment (e.g. while the system shows
         * an overlay). Keep the previous title for up to 3 s so the profile and
         * the on-foot / vehicle mode are not reset by a blip. */
        if (!tid[0] && last[0] && !first) {
            if (++empty_reads <= 3) {
                if (empty_reads == 1) KLOG("title read empty (app_id=0x%x): keeping %s for now\n", (unsigned)app, last);
                snprintf(tid, sizeof(tid), "%s", last);
            }
        } else empty_reads = 0;
#if KBM_DIAG_ONLY
        if ((tick % 2) == 0) focus_probe(app);
#endif
        uint64_t now = mono_ns();
        if (!strcmp(tid, KBM_LAUNCHER_TID)) {
            /* our launcher is in the foreground: let its notification show, then close it */
            if (!launcher_seen_ns) launcher_seen_ns = now;
            if (now - launcher_seen_ns >= 1500000000ull) {
                int rc = sceSystemServiceKillApp(app, -1, 0, 0);
                KLOG("closed home-screen launcher %s (app_id=0x%x) rc=0x%x\n", KBM_LAUNCHER_TID, (unsigned)app, (unsigned)rc);
                launcher_seen_ns = 0;
                pthread_mutex_lock(&g_lock);
                int want_page = g_cfg.open_settings_on_launch;
                pthread_mutex_unlock(&g_lock);
                if (want_page) open_browser_at = now + 800000000ull;  /* after the app is gone */
            }
            tid[0] = 0;   /* not a game: no profile/native decisions for it */
            app = 0;
        } else {
            launcher_seen_ns = 0;
        }
        if (g_open_settings_req) {
            /* F11: no launcher to close; a running game stays suspended behind the browser */
            g_open_settings_req = 0;
            NOTIFY("%s", kbm_tr("Control Hub: abriendo ajustes. Boton PS (tecla Windows) para volver al juego",
                                "Control Hub: opening settings. PS button (Windows key) to go back to the game"));
            open_browser_at = now;
        }
        if (open_browser_at && now >= open_browser_at) {
            open_browser_at = 0;
            int rc = sceSystemServiceLaunchWebBrowser(KBM_SETTINGS_URL, NULL);
            KLOG("settings page in PS5 browser: sceSystemServiceLaunchWebBrowser(%s) rc=0x%x\n", KBM_SETTINGS_URL, (unsigned)rc);
            if (rc == 0) {
                pthread_mutex_lock(&g_lock);
                set_pointer_locked(1, "settings page opened");
                pthread_mutex_unlock(&g_lock);
            }
        }
        pthread_mutex_lock(&g_lock);
        int calib = -1, calib_dz = 0;
        int mode_msg = -1;                          /* on foot / vehicle switch to announce */
        if (g_rt.has_layers && g_engine.layer != last_layer) {
            if (last_layer >= 0 && g_cfg.notify_mode) mode_msg = g_engine.layer;
            last_layer = g_engine.layer;
        } else if (!g_rt.has_layers) last_layer = -1;
        char calib_prof[64] = "";
        if (g_engine.calib_result != -1) {           /* dead-zone finder finished */
            calib = g_engine.calib_result;
            g_engine.calib_result = -1;
            KbmProfile *cp = kbm_config_profile(&g_cfg, g_rt.profile);
            if (calib >= 0 && cp) {
                cp->deadzone = calib;
                kbm_profile_clamp(cp);
                calib_dz = cp->deadzone;
                snprintf(calib_prof, sizeof(calib_prof), "%s", cp->name);
                config_changed(NULL);
            }
        }
        int changed = first || strcmp(tid, last) != 0;
        if (changed) {
            g_overlay = 0;                              /* new game (or closed): leave the menu state */
            if (g_engine.layer != KBM_LAYER_FOOT) KLOG("MODE -> on foot (title changed to %s)\n", tid[0] ? tid : "none");
            kbm_set_layer(&g_engine, KBM_LAYER_FOOT);   /* new game: start on foot */
            kbm_reset_motion(&g_engine);                /* don't carry mouse motion across profiles */
            apply_profile_locked(tid);
            if (tid[0]) {
                set_pointer_locked(0, "game started");
                set_stick_locked(0, "game started");
                KLOG("title %s \"%s\": profile=%s (%s)%s\n", tid, g_rt.title_name[0] ? g_rt.title_name : "?",
                     g_rt.profile, g_rt.title_source, g_rt.native_suggested ? " [db: native KB+M on PS5]" : "");
            }
        }
        int native = tid[0] && g_cfg.native_switch && kbm_config_title_is_native(&g_cfg, tid);
        char prof[KBM_ID_LEN], game[64], pname[64];
        snprintf(prof, sizeof(prof), "%s", g_rt.profile);
        snprintf(game, sizeof(game), "%s", g_rt.title_name[0] ? g_rt.title_name : tid);
        {
            const KbmProfile *pp = kbm_config_profile_c(&g_cfg, g_rt.profile);
            snprintf(pname, sizeof(pname), "%s", pp ? pp->name : g_rt.profile);
        }
        int suggest = g_rt.native_suggested;
        /* capture timeout */
        if (g_rt.capture_active && now - g_capture_started_ns > KBM_CAPTURE_TIMEOUT_S * 1000000000ull) {
            g_rt.capture_active = 0;
            kbm_capture_cancel(&g_engine);
            snprintf(g_rt.cap_result, sizeof(g_rt.cap_result), "timeout");
        }
        g_rt.uptime_s = (uint32_t)((now - g_start_ns) / 1000000000ull);
        g_rt.layer = g_engine.layer;
        g_rt.idle_s = kbm_bridge_idle_seconds();
        if ((tick % 5) == 4) {
            g_rt.kb_reports_5s = g_win_kb; g_rt.mouse_reports_5s = g_win_mouse;
            g_win_kb = 0; g_win_mouse = 0;
        }
        int dirty = g_cfg_dirty;
        pthread_mutex_unlock(&g_lock);
        if (mode_msg >= 0)
            NOTIFY("%s", mode_msg == KBM_LAYER_VEHICLE ? kbm_tr("Control Hub: modo vehiculo", "Control Hub: vehicle mode")
                       : mode_msg == KBM_LAYER_BIKE ? kbm_tr("Control Hub: modo bici", "Control Hub: bike mode")
                       : mode_msg == KBM_LAYER_AIR ? kbm_tr("Control Hub: modo aire", "Control Hub: aircraft mode")
                                                   : kbm_tr("Control Hub: modo a pie", "Control Hub: on-foot mode"));
        if (calib >= 0) {
            KLOG("dead-zone finder: %d -> profile %s deadzone=%d\n", calib, calib_prof, calib_dz);
            NOTIFY2("Control Hub: zona muerta = %d (perfil %s). Ajustable en la pagina", "Control Hub: dead zone = %d (profile %s). Adjustable on the page", calib_dz, calib_prof);
        } else if (calib == -2 || calib == -3) {
            KLOG("dead-zone finder: %s\n", calib == -2 ? "cancelled" : "no click before the end of the ramp");
            NOTIFY("%s", calib == -2 ? kbm_tr("Control Hub: medicion cancelada", "Control Hub: measurement cancelled")
                                     : kbm_tr("Control Hub: no hubo clic; la zona muerta no cambio", "Control Hub: no click; dead zone unchanged"));
        }

        if (changed || app != last_app) {
            KLOG("GAME %s (app_id=0x%x) -> profile=%s%s\n", tid[0] ? tid : "none", (unsigned)app, prof,
                 native ? " NATIVE" : "");
            last_app = app;
        }
        if (changed && !first) {
            if (tid[0] && !native) NOTIFY("Control Hub: %s -> %s%s", game, pname,
                                          suggest ? kbm_tr(" (tiene teclado/mouse nativo: F11)", " (supports keyboard/mouse natively: F11)") : "");
        }
        if (KBM_DIAG_ONLY) {
            if (changed && native) KLOG("DIAG: %s is marked native; bridge build would release the receiver here\n", tid);
        } else if (native && g_want_capture) {
            g_want_capture = 0;
            KLOG("native title %s: releasing receiver to the PS5\n", tid);
            NOTIFY2("Control Hub: %s usa teclado/mouse nativo. Receptor liberado", "Control Hub: %s uses native keyboard/mouse. Receiver released", game);
        } else if (!native && !g_want_capture) {
            g_want_capture = 1;
            KLOG("left native title: retaking receiver\n");
            NOTIFY("%s", kbm_tr("Control Hub: retomando teclado/mouse", "Control Hub: taking keyboard/mouse back"));
        }
        pthread_mutex_lock(&g_lock);
        refresh_status_locked();
        pthread_mutex_unlock(&g_lock);
        if (!g_want_capture) g_last_input_ns = now;  /* native time is not idle time */
        if (g_pointer_notify >= 0) {
            int on = g_pointer_notify;
            g_pointer_notify = -1;
            if (on) NOTIFY("%s", kbm_tr("Control Hub: modo puntero (mouse = cursor). F9 o boton PS para volver",
                                        "Control Hub: pointer mode (mouse = cursor). F9 or PS button to go back"));
            else NOTIFY("%s", kbm_tr("Control Hub: mouse = camara", "Control Hub: mouse = camera"));
        }
        if (g_pause_notify >= 0) {
            int on = g_pause_notify;
            g_pause_notify = -1;
            if (on == 2)
                NOTIFY("%s", kbm_tr("Control Hub: volviste al DualSense, volante en pausa. Toca un boton del volante o el acelerador para volver",
                                    "Control Hub: back to your DualSense, wheel paused. Press a wheel button or the gas to switch back"));
            else if (on == 4)
                NOTIFY("%s", kbm_tr("Control Hub en pausa: usa tu DualSense (prendelo con su boton PS). Create + Options 1 s en el volante para volver",
                                    "Control Hub paused: use your DualSense (turn it on with its PS button). Hold Create + Options 1 s on the wheel to come back"));
            else if (on == 5)
                NOTIFY("%s", kbm_tr("Control Hub: de vuelta al volante (apaga el DualSense si el juego no responde)",
                                    "Control Hub: back to the wheel (turn the DualSense off if the game doesn't respond)"));
            else if (on == 3)
                NOTIFY("%s", kbm_tr("Control Hub: de vuelta al volante, apagando el DualSense",
                                    "Control Hub: back to the wheel, turning the DualSense off"));
            else if (on && f12_toggle_on())
                NOTIFY("%s", kbm_tr("Control Hub: teclado y mouse apagados, juega con tu DualSense. F12 = teclado y mouse otra vez",
                                    "Control Hub: keyboard & mouse off, play with your DualSense. F12 = keyboard & mouse again"));
            else if (on) NOTIFY("%s", kbm_tr("Control Hub: DualSense virtual apagado. Usa tu DualSense; F6 para volver (apaga antes el DualSense)",
                                        "Control Hub: virtual DualSense off. Use your DualSense; F6 to come back (turn the DualSense off first)"));
        }
        if (g_stick_notify >= 0) {
            int on = g_stick_notify;
            g_stick_notify = -1;
            if (on) NOTIFY("%s", kbm_tr("Control Hub: modo stick (mouse = stick derecho, WASD = stick izquierdo) para minijuegos. F7 para volver",
                                        "Control Hub: stick mode (mouse = right stick, WASD = left stick) for minigames. F7 to go back"));
            else NOTIFY("%s", kbm_tr("Control Hub: punteria 1:1 del mouse de nuevo", "Control Hub: 1:1 mouse aim again"));
        }
        {   /* GTA VI extras: say once per game session what happened */
            static int said_on, said_blocked, said_unsup;
            char st[16];
            pthread_mutex_lock(&g_lock);
            snprintf(st, sizeof(st), "%s", g_rt.gta6);
            pthread_mutex_unlock(&g_lock);
            if (!st[0] || !strcmp(st, "off")) said_on = said_blocked = said_unsup = 0;
            else if (!strcmp(st, "active") && !said_on) {
                said_on = 1;
                NOTIFY("%s", kbm_tr("Control Hub GTA VI: punteria 1:1 del mouse y deteccion de vehiculos activas. F7 = modo stick para minijuegos",
                                    "Control Hub GTA VI: 1:1 mouse aim and vehicle detection on. F7 = stick mode for minigames"));
            } else if (!strcmp(st, "blocked") && !said_blocked) {
                said_blocked = 1;
                NOTIFY("%s", kbm_tr("Control Hub GTA VI: otro parche usa esa memoria (VI-Patch \"No clothing\"?): punteria 1:1 apagada, deteccion de vehiculos activa",
                                    "Control Hub GTA VI: another patch uses that memory (VI-Patch \"No clothing\"?): 1:1 aim off, vehicle detection on"));
            } else if (!strcmp(st, "unsupported") && !said_unsup) {
                said_unsup = 1;
                NOTIFY("%s", kbm_tr("Control Hub GTA VI: version del juego no soportada (hace falta 01.002.001): camara normal con el mouse",
                                    "Control Hub GTA VI: game version not supported (needs 01.002.001): normal mouse camera"));
            }
        }
        gta6_save_learned_if_dirty(KBM_GTA6_LEARNED);
        if (dirty) save_config();
        if ((tick % 30) == 0) update_ip();
        if ((tick % 5) == 0) refresh_autostart();
        pthread_mutex_lock(&g_lock);
        ds_check_locked();
        pthread_mutex_unlock(&g_lock);
        snprintf(last, sizeof(last), "%s", tid);
        first = 0;
        ++tick;
        for (int i = 0; i < 10 && !g_open_settings_req && g_running && !g_stop_requested; ++i) {
            sleep_ns(100000000ull);   /* 1 s, but react to F11 within ~0.1 s */
            /* game or PS5 menu on screen? (every 200 ms while a game is running) */
            if ((i & 1) || !tid[0] || app <= 0 || g_focus_ok == 0 || KBM_DIAG_ONLY) continue;
            int fa = 0, rc = focused_app_id(&fa);
            if (rc != 0) {
                g_focus_ok = 0;
                KLOG("focus: sceSystemServiceGetAppFocusedAppStatus rc=0x%x -> using the PS key to switch to the menu profile\n", (unsigned)rc);
                continue;
            }
            if (g_focus_ok != 1) { g_focus_ok = 1; KLOG("focus: detection works (focused=0x%x game=0x%x)\n", (unsigned)fa, (unsigned)app); }
            pthread_mutex_lock(&g_lock);
            g_rt.focus_auto = 1;
            if (fa != app) {
                if (!g_overlay) KLOG("focus: 0x%x (not the game)\n", (unsigned)fa);
                set_overlay_locked(1, "PS5 menu has focus");
            } else {
                set_overlay_locked(0, "game has focus");
                if (g_engine.pointer_mode) set_pointer_locked(0, "game has focus again");
            }
            pthread_mutex_unlock(&g_lock);
        }
    }
    if (g_cfg_dirty) save_config();
    return NULL;
}

/* ---------------------------------------------------------------- keyboard and mouse from a PC (issue #8) */
/* The browser page /play sends boot-style reports over a WebSocket (kbm_netin.c); they go
 * through on_report like a USB device, as engine owner KBM_NET_OWNER. */
#define KBM_NET_OWNER MAX_WORKERS
static KbmSinkCtx g_net_ctx;
static int on_report(void *user, int kind, const uint8_t *buf, uint32_t len, uint64_t t_ns);

static int net_enabled(void *u) {
    (void)u;
    pthread_mutex_lock(&g_lock);
    int on = g_cfg.lan_input && !KBM_DIAG_ONLY;
    pthread_mutex_unlock(&g_lock);
    return on;
}
static void net_report(void *u, int kind, const uint8_t *r, size_t n) {
    (void)u;
    on_report(&g_net_ctx, kind == KBM_NET_KEYS ? KBM_KIND_KEYBOARD : KBM_KIND_MOUSE, r, (uint32_t)n, mono_ns());
    pthread_mutex_lock(&g_lock);
    ++g_rt.lan_reports;
    pthread_mutex_unlock(&g_lock);
}
static void net_connected(void *u, int on, const char *peer) {
    (void)u;
    pthread_mutex_lock(&g_lock);
    if (on) {
        memset(&g_net_ctx, 0, sizeof(g_net_ctx));
        g_net_ctx.owner = KBM_NET_OWNER;
        g_net_ctx.mfmt.mode = KBM_MFMT_HID16;    /* 16-bit X/Y, large moves carried over */
        g_net_ctx.mfmt.known = 1;
        snprintf(g_rt.lan_peer, sizeof(g_rt.lan_peer), "%s", peer ? peer : "?");
    } else {
        kbm_disconnect(&g_engine, KBM_NET_OWNER);   /* release every key and button */
        g_rt.lan_peer[0] = 0;
    }
    pthread_mutex_unlock(&g_lock);
    KLOG("LAN: PC %s %s\n", peer ? peer : "?", on ? "connected" : "left");
    if (on) NOTIFY2("Control Hub: teclado y mouse de la PC %s", "Control Hub: keyboard and mouse from PC %s", peer ? peer : "?");
    else NOTIFY2("Control Hub: la PC %s se desconecto", "Control Hub: PC %s disconnected", peer ? peer : "?");
}

/* ---------------------------------------------------------------- real DualSense off (v0.22, opt-in) */
/* See kbm_dsoff.h. g_dsoff_req hands one device id to the Ghostcontrol main loop, which
 * calls shellui_pad_disconnect_device() (SceShellUI) and reports back. */
static KbmDsTracker g_ds;
static uint64_t g_dsoff_req, g_dsoff_busy;
static int g_dev_lines_logged, g_ds_noid_logged;
/* v0.24 automatic switch: the DualSense was turned back on while the wheel/controller was
 * playing -> pause (like F6). A deliberate wheel/controller press brings Control Hub back. */
static int g_auto_paused, g_auto_rest_seen;
static uint64_t g_auto_paused_ns;
static KbmCombo g_combo;      /* v0.25: Create + Options held 1 s on the wheel / controller */
static uint64_t g_force_dsoff_until;   /* v0.26: the combo turns the DualSense off even without the setting */

/* Called every frame, active or paused. */
static void switch_combo_locked(void) {
    if (KBM_DIAG_ONLY || (!g_rt.wheel && !g_pad.connected)) { g_combo.since = 0; return; }
    if (!kbm_combo_step(&g_combo, g_pad.buttons, mono_ns())) return;
    if (!g_rt.paused) {
        set_paused_locked(1, "wheel/controller combo");
        g_auto_paused = g_cfg.ds_auto_off;      /* with the switch setting, a press brings it back */
        g_auto_rest_seen = 0; g_auto_paused_ns = mono_ns();
        g_pause_notify = 4;
    } else {
        g_auto_paused = 0;
        kbm_ds_forget_done(&g_ds);
        set_paused_locked(0, "wheel/controller combo");
        g_force_dsoff_until = mono_ns() + 10000000000ull;   /* asked for explicitly: turn the DualSense off */
        g_pause_notify = 3;
    }
}

static void ds_line_locked(const char *line, const char *src) {
    if (!strstr(line, "DEVICE_")) return;
    if (g_dev_lines_logged < 60) {             /* learn the real format from testers' logs */
        ++g_dev_lines_logged;
        KLOG("DEV %s: %.300s\n", src, line);
    }
    KbmDevEvent e;
    if (!kbm_dev_parse_klog(line, &e)) return;
    if (!strcmp(src, "klog") && kbm_dev_is_real_added(&e) && g_cfg.ds_auto_off && !KBM_DIAG_ONLY &&
        g_rt.vda && !g_rt.paused && (g_rt.wheel || g_pad.connected)) {
        set_paused_locked(1, "DualSense turned back on");
        g_auto_paused = 1; g_auto_rest_seen = 0; g_auto_paused_ns = mono_ns();
        g_pause_notify = 2;
    }
    if (kbm_ds_track(&g_ds, &e)) {
        KLOG("DEV real controller %s: 0x%llx (battery=%d subType=%d)%s, %d connected\n",
             e.event == KBM_DEV_ADDED ? "on" : "off", (unsigned long long)e.id, e.battery, e.subtype,
             e.event == KBM_DEV_ADDED && kbm_ds_is_done(&g_ds, e.id) ? " - turned on again by the user: left alone" : "",
             g_ds.n_on);
        g_rt.ds_seen = g_ds.n_on;
    }
}

void kbm_bridge_klog_line(const char *line) {
    if (!line) return;
    pthread_mutex_lock(&g_lock);
    ds_line_locked(line, "klog");
    pthread_mutex_unlock(&g_lock);
}

/* Controllers connected before Control Hub started: look for their lines in the kernel
 * message buffer, if the PS5 offers it. Only logged; harmless when missing. */
static void ds_scan_msgbuf(void) {
    size_t len = 0;
    if (sysctlbyname("kern.msgbuf", NULL, &len, NULL, 0) != 0 || !len) {
        KLOG("DEV kern.msgbuf not available (errno %d): only controllers turned on from now are seen\n", errno);
        return;
    }
    if (len > (1u << 20)) len = 1u << 20;
    char *b = (char *)malloc(len + 1);
    if (!b) return;
    if (sysctlbyname("kern.msgbuf", b, &len, NULL, 0) != 0) { KLOG("DEV kern.msgbuf read errno %d\n", errno); free(b); return; }
    b[len] = 0;
    int lines = 0;
    pthread_mutex_lock(&g_lock);
    for (char *p = b; p && *p;) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (strstr(p, "DEVICE_")) { ++lines; ds_line_locked(p, "msgbuf"); }
        p = nl ? nl + 1 : NULL;
    }
    int n = g_ds.n_on;
    pthread_mutex_unlock(&g_lock);
    KLOG("DEV kern.msgbuf: %u bytes, %d device lines, %d real controller(s) connected\n", (unsigned)len, lines, n);
    free(b);
}

/* Once a second: a wheel or controller is in use, the virtual DualSense is up and the
 * setting is on -> ask for the next real controller to be turned off. */
static void ds_check_locked(void) {
    int forced = g_force_dsoff_until && mono_ns() < g_force_dsoff_until;
    if (g_force_dsoff_until && !forced) {
        g_force_dsoff_until = 0;
        KLOG("DEV combo: DualSense not turned off within 10 s\n");
    }
    if (KBM_DIAG_ONLY || (!g_cfg.ds_auto_off && !forced) || !g_rt.vda || g_rt.paused) return;
    if (!g_rt.wheel && !g_pad.connected) return;
    if (g_dsoff_req || g_dsoff_busy) return;
    uint64_t id = kbm_ds_pick(&g_ds);
    if (id) g_force_dsoff_until = 0;
    if (!id && forced) {
        g_force_dsoff_until = 0;
        KLOG("DEV combo: no real controller known to turn off\n");
        g_pause_notify = 5;            /* "turn the DualSense off if the game doesn't respond" */
        return;
    }
    if (!id) {
        if (!g_ds_noid_logged) {
            g_ds_noid_logged = 1;
            KLOG("DEV ds_auto_off: no real controller known (turned on before Control Hub started?)\n");
        }
        return;
    }
    g_dsoff_req = id;
    KLOG("DEV ds_auto_off: asking to turn off 0x%llx\n", (unsigned long long)id);
}

/* Paused by the switch above: a deliberate wheel / controller press switches back. */
static void ds_auto_resume_locked(void) {
    if (!g_auto_paused) return;
    if (!g_rt.paused) { g_auto_paused = 0; return; }       /* resumed some other way (F6, page) */
    if (!g_cfg.ds_auto_off || (!g_rt.wheel && !g_pad.connected)) return;
    if (mono_ns() - g_auto_paused_ns < 1500000000ull) return;   /* hands still on the wheel */
    if (g_pad.buttons & (KBM_BTN_CREATE | KBM_BTN_OPTIONS)) return;   /* maybe the switch combo: leave it to that */
    if (kbm_pad_at_rest(g_pad.buttons, g_pad.l2, g_pad.r2)) { g_auto_rest_seen = 1; return; }
    if (!g_auto_rest_seen || !kbm_pad_deliberate(g_pad.buttons, g_pad.l2, g_pad.r2)) return;
    g_auto_paused = 0;
    kbm_ds_forget_done(&g_ds);                  /* the DualSense may be turned off again */
    set_paused_locked(0, "wheel / controller pressed");
    g_pause_notify = 3;
}

uint64_t kbm_bridge_take_dsoff(void) {
    pthread_mutex_lock(&g_lock);
    uint64_t id = g_dsoff_req;
    g_dsoff_req = 0;
    g_dsoff_busy = id;
    pthread_mutex_unlock(&g_lock);
    return id;
}

void kbm_bridge_dsoff_result(uint64_t id, int rc) {
    pthread_mutex_lock(&g_lock);
    kbm_ds_mark_done(&g_ds, id);                /* never twice, whatever happened */
    g_dsoff_busy = 0;
    if (rc == 0) ++g_rt.ds_off;
    pthread_mutex_unlock(&g_lock);
    KLOG("DEV ds_auto_off: 0x%llx -> %d\n", (unsigned long long)id, rc);
    if (rc == 0)
        NOTIFY("%s", kbm_tr("Control Hub: apague tu DualSense para que el juego use el volante o mando. Boton PS lo vuelve a prender",
                            "Control Hub: turned your DualSense off so the game uses the wheel or controller. Its PS button turns it back on"));
    else
        NOTIFY("%s", kbm_tr("Control Hub: no pude apagar tu DualSense. Apagalo a mano (boton PS > Accesorios)",
                            "Control Hub: couldn't turn your DualSense off. Turn it off by hand (PS button > Accessories)"));
}

/* ---------------------------------------------------------------- public */
int kbm_bridge_start(kbm_inject_cb inject, kbm_notify_cb notify) {
    if (!inject) return -1;
    g_inject = inject;
    g_notify = notify;
    g_start_ns = mono_ns();
    g_last_input_ns = g_start_ns;
    kbm_init(&g_engine);
    memset(&g_rt, 0, sizeof(g_rt));
    g_rt.version = KBM_VERSION;
    g_rt.diag = KBM_DIAG_ONLY;
    {
        char mmsg[256];
        if (kbm_migrate_settings(KBM_OLD_CFG_DIR, KBM_CFG_DIR, mmsg, sizeof(mmsg)) != 0 || mmsg[0]) KLOG("%s\n", mmsg);
        if (file_exists(KBM_OLD_AUTOSTART_ELF) && !file_exists(KBM_AUTOSTART_ELF))
            KLOG("etaHEN: %s is from PS5 KBM Bridge; replace it with ps5-control-hub.elf\n", KBM_OLD_AUTOSTART_ELF);
    }
    load_config();
    read_launch_hint();
    ds_scan_msgbuf();
    {
        int id = -1;
        int rc = sceSystemServiceParamGetInt(KBM_SYS_PARAM_LANG, &id);
        g_sys_lang = rc == 0 ? kbm_lang_from_system(id) : KBM_LANG_AUTO;
        g_rt.sys_lang = g_sys_lang;
        KLOG("system language: rc=0x%x id=%d -> %s (setting: %s)\n", (unsigned)rc, id,
             g_sys_lang == KBM_LANG_ES ? "es" : g_sys_lang == KBM_LANG_EN ? "en" : "unknown, using English",
             kbm_lang_code(g_cfg.lang));
    }
    apply_profile_locked("");
    refresh_status_locked();
    gta6_load_learned(KBM_GTA6_LEARNED);
    g_running = 1;

    g_api.cfg = &g_cfg; g_api.rt = &g_rt; g_api.user = NULL;
    g_api.lock = lock; g_api.unlock = unlock; g_api.config_changed = config_changed;
    g_api.capture_start = capture_start; g_api.capture_cancel = capture_cancel; g_api.stop = api_stop;
    g_api.set_autostart = api_set_autostart;
    g_api.set_pointer = api_set_pointer;
    g_api.set_stick = api_set_stick;
    g_api.set_paused = api_set_paused;
    g_api.set_layer = api_set_layer;
    g_api.profiles_dir = KBM_PROFILES_DIR;
    g_api.retake = api_retake;
    g_api.gearscan = api_gearscan;
    g_api.gearscan_file = KBM_GEARSCAN_FILE;
    g_api.activate = api_activate;
    g_api.diag_extra = api_diag_extra;
    /* Single instance: the settings port doubles as a lock. If it is taken,
     * another bridge (e.g. autostarted by etaHEN) already owns the receiver. */
    if (kbm_http_start(KBM_HTTP_PORT, &g_api) != 0) {
        int e = errno;
        KLOG("settings server :%d failed errno=%d: another bridge is probably running; exiting\n", KBM_HTTP_PORT, e);
        NOTIFY("%s", kbm_tr("Control Hub: ya esta corriendo (ajustes en http://IP-PS5:8099)",
                            "Control Hub: already running (settings at http://PS5-IP:8099)"));
        g_running = 0;
        return -5;
    }
    KLOG("settings server on port %d\n", KBM_HTTP_PORT);
    {
        KbmNetInCb cb = { NULL, net_enabled, net_report, net_connected };
        if (kbm_netin_start(KBM_NETIN_PORT, &cb) == 0) KLOG("LAN keyboard/mouse server on port %d (setting lan_input)\n", KBM_NETIN_PORT);
        else KLOG("LAN keyboard/mouse server :%d failed errno=%d\n", KBM_NETIN_PORT, errno);
    }

    pthread_t a, b, c;
    if (pthread_create(&a, NULL, inject_thread, NULL) != 0) { g_running = 0; return -2; }
    pthread_detach(a);
    if (pthread_create(&b, NULL, scanner_thread, NULL) != 0) { g_running = 0; return -3; }
    pthread_detach(b);
    if (pthread_create(&c, NULL, watch_thread, NULL) != 0) { g_running = 0; return -4; }
    pthread_detach(c);
#if KBM_DIAG_ONLY
    pthread_t d;
    if (pthread_create(&d, NULL, remote_probe_thread, NULL) == 0) pthread_detach(d);
#endif
    KLOG("firmware 0x%08x\n", (unsigned)kernel_get_fw_version());
    KLOG("v" KBM_VERSION "%s started: profile=%s hz=%d auto_activate=%d native_switch=%d idle_exit_min=%d autostart_elf=%d\n",
         KBM_DIAG_ONLY ? " DIAG" : "", g_rt.profile, g_rt.hz, g_cfg.auto_activate, g_cfg.native_switch,
         g_cfg.idle_exit_min, file_exists(KBM_AUTOSTART_ELF));
    return 0;
}

int kbm_bridge_activation_requested(void) { return KBM_DIAG_ONLY ? 0 : g_activation_requested; }
int kbm_bridge_f12_toggle(void) {
    pthread_mutex_lock(&g_lock);
    int t = f12_toggle_on();
    pthread_mutex_unlock(&g_lock);
    return t;
}
int kbm_bridge_standby(void) { return g_standby && !g_activation_requested; }
void kbm_bridge_activation_failed(void) {
    pthread_mutex_lock(&g_lock);
    g_activation_requested = 0;
    if (f12_toggle_on()) g_standby = 1;
    refresh_status_locked();
    pthread_mutex_unlock(&g_lock);
}
int kbm_bridge_stop_requested(void) { return g_stop_requested; }
uint32_t kbm_bridge_idle_limit_s(void) {
    pthread_mutex_lock(&g_lock);
    uint32_t m = (uint32_t)g_cfg.idle_exit_min;
    pthread_mutex_unlock(&g_lock);
    return m * 60u;
}
uint32_t kbm_bridge_idle_seconds(void) {
    uint64_t last = g_last_input_ns, now = mono_ns();
    if (!last || now <= last) return 0;
    return (uint32_t)((now - last) / 1000000000ull);
}
void kbm_bridge_enable_injection(void) { if (!KBM_DIAG_ONLY) g_injection_enabled = 1; }
void kbm_bridge_disable_injection(void) { g_injection_enabled = 0; }
int kbm_bridge_is_paused(void) {
    pthread_mutex_lock(&g_lock);
    int p = g_rt.paused;
    pthread_mutex_unlock(&g_lock);
    return p;
}
void kbm_bridge_set_paused(int on) {
    pthread_mutex_lock(&g_lock);
    set_paused_locked(on ? 1 : 0, "virtual DualSense");
    pthread_mutex_unlock(&g_lock);
}
void kbm_bridge_set_vda(int created) {
    pthread_mutex_lock(&g_lock);
    g_rt.vda = created;
    refresh_status_locked();
    pthread_mutex_unlock(&g_lock);
}
void kbm_bridge_shutdown(void) {
    g_injection_enabled = 0;
    g_raw_active = 0;
    gta6_shutdown();
    gta6_save_learned_if_dirty(KBM_GTA6_LEARNED);
    g_stop_requested = 1;
    /* wait for the worker to tear down (and hand the receiver back) */
    for (int i = 0; i < 30; ++i) {
        pthread_mutex_lock(&g_lock);
        int busy = workers_busy_locked();
        pthread_mutex_unlock(&g_lock);
        if (!busy) break;
        sleep_ns(100000000ull);
    }
    if (g_cfg_dirty) save_config();
    kbm_http_stop();
    kbm_netin_stop();
    g_running = 0;
}
