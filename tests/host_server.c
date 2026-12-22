/* SPDX-License-Identifier: GPL-3.0-or-later
 * Host test server: the real kbm_http + kbm_api + config code with a fake
 * bridge (simulated running game, capture answered by a fake key press).
 * Usage: ./host_server PORT [CONFIG_OUT_PATH|-] [TITLE_ID]
 */
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/kbm_http.h"
#include "../src/kbm_netin.h"
#include "../src/kbm_keys.h"
#include "../src/kbm_profiles_io.h"

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static KbmConfig cfg;
static KbmRuntime rt;
static volatile int stop_flag = 0;
static const char *cfg_path = NULL;
static int changes = 0;

static void lk(void *u) { (void)u; pthread_mutex_lock(&mu); }
static void ul(void *u) { (void)u; pthread_mutex_unlock(&mu); }
static void save(void) {
    static char buf[65536];
    int n = kbm_config_write(&cfg, buf, sizeof(buf));
    if (cfg_path && n > 0) { FILE *f = fopen(cfg_path, "w"); if (f) { fwrite(buf, 1, (size_t)n, f); fclose(f); } }
}
static void changed(void *u) {
    (void)u; ++changes;
    char tid[12]; snprintf(tid, sizeof(tid), "%s", rt.title);
    kbm_runtime_set_title(&rt, &cfg, tid);
    rt.hz = kbm_config_effective_hz(&cfg);
    save();
}
static void *fake_press(void *arg) {
    (void)arg;
    usleep(400000);
    pthread_mutex_lock(&mu);
    if (rt.capture_active) {
        uint8_t code = (uint8_t)kbm_key_from_name("H");
        char moved[64];
        kbm_config_bind(&cfg, rt.cap_profile, rt.cap_action, rt.cap_slot, code, moved, sizeof(moved));
        snprintf(rt.cap_result, sizeof(rt.cap_result), "H");
        rt.capture_active = 0;
        changed(NULL);
    }
    pthread_mutex_unlock(&mu);
    return NULL;
}
static void cap_start(void *u) { (void)u; pthread_t t; pthread_create(&t, NULL, fake_press, NULL); pthread_detach(t); }
static void cap_cancel(void *u) { (void)u; }
static void do_stop(void *u) { (void)u; stop_flag = 1; }
static int fake_autostart(void *u, int on, char *msg, size_t n) {
    (void)u;
    if (!rt.autostart_avail) { snprintf(msg, n, "Primero copia ps5-control-hub.elf a /data/etaHEN/payloads/ por FTP"); return -1; }
    pthread_mutex_lock(&mu); rt.autostart_on = on; pthread_mutex_unlock(&mu);
    return 0;
}

static void fake_pointer(void *u, int on) { (void)u; rt.pointer_mode = on; }
static void fake_layer(void *u, int l) { (void)u; rt.layer = l; }
static void fake_stick(void *u, int on) { (void)u; rt.stick_mode = on; }
static void fake_pause(void *u, int on) { (void)u; rt.paused = on; }
static int retakes = 0;
static void fake_retake(void *u) { (void)u; ++retakes; }
static int scan_on = 0;
static int fake_gearscan(void *u, int a, char *m, size_t n) {
    (void)u;
    if (a == 1) { FILE *f = fopen("gearscan_host.bin", "wb"); if (f) { fwrite("GSC1test", 1, 8, f); fclose(f); } }
    if (a >= 0) scan_on = a;
    snprintf(m, n, "%s|%d|1|detect|1|0a2df1d8", scan_on ? "on" : "off", scan_on ? 7 : 0);
    return scan_on;
}
static int activations = 0;
static void fake_activate(void *u) {
    (void)u; pthread_mutex_lock(&mu); ++activations;
    snprintf(rt.status, sizeof(rt.status), "active"); rt.vda = 1;
    pthread_mutex_unlock(&mu);
}
static int fake_diag(void *u, char *buf, size_t n) { (void)u; return snprintf(buf, n, "--- system ---\nfirmware: host test\n"); }

/* issue #8: the real network keyboard/mouse server; reports only counted here */
static int net_on(void *u) { (void)u; pthread_mutex_lock(&mu); int on = cfg.lan_input; pthread_mutex_unlock(&mu); return on; }
static void net_rep(void *u, int kind, const uint8_t *r, size_t n) {
    (void)u; (void)n;
    pthread_mutex_lock(&mu); ++rt.lan_reports; pthread_mutex_unlock(&mu);
    printf("LAN %s %02x %02x %02x %02x %02x %02x %02x %02x\n", kind == KBM_NET_KEYS ? "keys" : "mouse", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
    fflush(stdout);
}
static void net_conn(void *u, int on, const char *peer) {
    (void)u; pthread_mutex_lock(&mu); snprintf(rt.lan_peer, sizeof(rt.lan_peer), "%s", on ? peer : ""); pthread_mutex_unlock(&mu);
}

int main(int argc, char **argv) {
    signal(SIGPIPE, SIG_IGN);
    int port = argc > 1 ? atoi(argv[1]) : 18099;
    cfg_path = (argc > 2 && strcmp(argv[2], "-")) ? argv[2] : NULL;
    kbm_config_defaults(&cfg);
    const char *pdir = getenv("KBM_PROFILES_DIR");   /* custom profile files (tests use a temp dir) */
    if (pdir) printf("custom profiles loaded: %d\n", kbm_profiles_load_dir(&cfg, pdir, NULL, NULL));
    memset(&rt, 0, sizeof(rt));
    rt.version = getenv("KBM_FAKE_VERSION") ? getenv("KBM_FAKE_VERSION") : "0.9-host";   /* README screenshots */
    {   /* simulated PS5 system language: KBM_SYS_LANG=en|es (default es) */
        const char *sl = getenv("KBM_SYS_LANG");
        rt.sys_lang = (sl && !strcmp(sl, "en")) ? KBM_LANG_EN : (sl && !strcmp(sl, "none")) ? KBM_LANG_AUTO : KBM_LANG_ES;
    }
    snprintf(rt.status, sizeof(rt.status), "active");
    rt.vda = 1; rt.receiver = 1;
    snprintf(rt.title, sizeof(rt.title), "%s", argc > 3 ? argv[3] : "PPSA04289");   /* RE2 (2019), EU */
    snprintf(rt.ip, sizeof(rt.ip), "127.0.0.1");
    if (getenv("KBM_FAKE_PAD")) snprintf(rt.pad, sizeof(rt.pad), "Xbox One/Series");
    rt.kb_reports_5s = 12; rt.mouse_reports_5s = 480; rt.e2i_p50_us = 2100; rt.e2i_p95_us = 3900;
    changed(NULL); changes = 0;
    rt.autostart_avail = 1; rt.etahen = 1;
    snprintf(rt.gta6, sizeof(rt.gta6), "off"); rt.gta6_vehicle = -1;
    if (getenv("KBM_FAKE_WHEEL")) {  /* G29 in PS mode, turned 90 degrees right, half gas, 2nd gear */
        snprintf(rt.pad, sizeof(rt.pad), "Logitech G29 (PS mode)");
        rt.wheel = 1; rt.wheel_ffb = 1; rt.wheel_max = 900; rt.wheel_lock = 720;
        if (!strcmp(getenv("KBM_FAKE_WHEEL"), "hori")) {   /* no motor, 270 degrees */
            snprintf(rt.pad, sizeof(rt.pad), "Hori Racing Wheel Apex"); rt.wheel_ffb = 0; rt.wheel_max = 270; rt.wheel_lock = 270;
        } rt.wheel_hw = 720; rt.wheel_angle = 90; rt.wheel_gas = 50; rt.wheel_gear = 2;
    }
    if (getenv("KBM_FAKE_GTA6")) {   /* GTA VI in a car with 1:1 aim (run with title PPSA38500) */
        snprintf(rt.gta6, sizeof(rt.gta6), "active"); rt.gta6_vehicle = 1; rt.gta6_class = 0x0a2df1d8; rt.layer = 1;
    }
    if (getenv("KBM_FAKE_STANDBY")) {   /* started by the GTAVI 60 FPS Patch bundle: F12 toggle, no virtual pad yet */
        snprintf(rt.status, sizeof(rt.status), "standby"); rt.vda = 0; rt.f12_toggle = 1;
        snprintf(rt.launched_by, sizeof(rt.launched_by), "GTAVI 60 FPS Patch");
    }
    KbmApi api = { &cfg, &rt, NULL, lk, ul, changed, cap_start, cap_cancel, do_stop, fake_autostart, fake_pointer, fake_layer, pdir, fake_retake, fake_diag, fake_stick, fake_pause, fake_activate, fake_gearscan, "gearscan_host.bin" };
    if (kbm_http_start(port, &api) != 0) { perror("kbm_http_start"); return 1; }
    {
        KbmNetInCb cb = { NULL, net_on, net_rep, net_conn };
        const char *np = getenv("KBM_NETIN_PORT");
        if (kbm_netin_start(np ? atoi(np) : port + 1000, &cb) != 0) perror("kbm_netin_start (LAN test only)");
    }
    printf("host_server listening on %d\n", port); fflush(stdout);
    while (!stop_flag) usleep(100000);
    printf("stop requested via API (changes=%d retakes=%d activations=%d)\n", changes, retakes, activations);
    kbm_http_stop();
    usleep(700000);
    return 0;
}
