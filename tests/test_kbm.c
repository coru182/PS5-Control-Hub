/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/kbm_engine.h"
#include "../src/kbm_config.h"
#include "../src/kbm_keys.h"
#include "../src/hid_boot.h"
#include "../src/kbm_pad.h"
#include "../src/kbm_gta6.h"
#include "../src/kbm_wheel.h"
#include "../src/kbm_migrate.h"
#include "../src/kbm_hidfix.h"
#include "../src/kbm_dsoff.h"
#include "../src/kbm_netin.h"
#include <sys/stat.h>
#include <unistd.h>
int gta6_test_learned(uint32_t vt);

#define MS(x) ((uint64_t)(x) * 1000000ull)

static void load_profile(KbmEngine *e, KbmConfig *c, const char *id) {
    kbm_profile_to_mapping(kbm_config_profile(c, id), &e->map);
}
static void kb(KbmEngine *e, uint8_t mods, uint8_t k1, uint8_t k2) {
    uint8_t r[8] = {mods, 0, k1, k2, 0, 0, 0, 0};
    assert(kbm_keyboard(e, 0, r, 8));
}

static void test_keys(void) {
    assert(kbm_key_from_name("w") == 0x1a && kbm_key_from_name("LSHIFT") == 0xe1);
    assert(kbm_key_from_name("mouse2") == KBM_KEY_MOUSE2 && kbm_key_from_name("") == 0);
    assert(kbm_key_from_name("BOGUS") == -1);
    assert(!strcmp(kbm_key_name(0x2c), "SPACE"));
    assert(kbm_key_reserved(KBM_KEY_F12) && kbm_key_reserved(KBM_KEY_F8) && kbm_key_reserved(KBM_KEY_F9) && kbm_key_reserved(KBM_KEY_F11) && kbm_key_reserved(KBM_KEY_F10));
}

static void test_re2r_defaults(void) {
    KbmConfig c; kbm_config_defaults(&c);
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "re2r");
    KbmFrame f;
    kbm_frame(&e, MS(0), &f);
    assert(f.buttons == 0 && f.lx == 128 && f.ly == 128 && f.rx == 128 && f.ry == 128);
    kb(&e, 0, 0x1a, 0x07);                         /* W + D */
    kbm_frame(&e, MS(1), &f);
    assert(f.lx == 218 && f.ly == 38);             /* normalised diagonal */
    kb(&e, 0x02, 0x15, 0);                          /* LSHIFT + R */
    kbm_frame(&e, MS(2), &f);
    assert((f.buttons & (KBM_BTN_L3 | KBM_BTN_SQUARE)) == (KBM_BTN_L3 | KBM_BTN_SQUARE));
    assert(f.lx == 128 && f.ly == 128);            /* W/D released */
    kb(&e, 0, 0x14, 0);                             /* Q = quick turn combo */
    kbm_frame(&e, MS(3), &f);
    assert((f.buttons & KBM_BTN_CIRCLE) && f.ly == 255);
    kb(&e, 0, 0, 0);
    uint8_t m[4] = {0x03, 0, 0, 0};                 /* LMB+RMB */
    assert(kbm_mouse(&e, 0, m, 4, MS(4)));
    kbm_frame(&e, MS(4), &f);
    assert((f.buttons & (KBM_BTN_R2 | KBM_BTN_L2)) == (KBM_BTN_R2 | KBM_BTN_L2) && f.l2 == 255 && f.r2 == 255);
    kbm_disconnect(&e, 0);
    kbm_frame(&e, MS(5), &f);
    assert(f.buttons == 0 && f.l2 == 0);
    kb(&e, 0x08, 0, 0);                             /* left Windows key */
    kbm_frame(&e, MS(6), &f);
    assert(f.buttons == KBM_BTN_PS);
    kb(&e, 0x80, 0, 0);                             /* right Windows key */
    kbm_frame(&e, MS(7), &f);
    assert(f.buttons == KBM_BTN_PS);
}

static void test_requiem_wheel(void) {
    KbmConfig c; kbm_config_defaults(&c);
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "requiem");
    KbmFrame f;
    uint8_t up[4] = {0, 0, 0, 1};
    kbm_mouse(&e, 0, up, 4, MS(100));
    kbm_frame(&e, MS(110), &f); assert(f.buttons & KBM_BTN_LEFT);   /* WHEEL_UP -> dpad left */
    kbm_frame(&e, MS(200), &f); assert(!(f.buttons & KBM_BTN_LEFT)); /* pulse ended (80 ms) */
    kb(&e, 0, 0x1b, 0);                                              /* X = quick turn */
    kbm_frame(&e, MS(201), &f); assert((f.buttons & KBM_BTN_CIRCLE) && f.ly == 255);
}

/* Same physical mouse motion must give the same stick at 60/120/250 Hz. */
static double mean_rx_at(int hz, int smooth, int *minv, int *maxv) {
    KbmEngine e; kbm_init(&e);
    e.map.sens = 8; e.map.smooth_ms = smooth; e.map.deadzone = 0;
    uint64_t t_mouse = 0, frame_ns = 1000000000ull / (uint64_t)hz;
    double sum = 0; int n = 0; *minv = 999; *maxv = -999;
    uint64_t next_frame = 0;
    for (uint64_t t = 0; t < MS(2000); t += 100000) {            /* 0.1 ms steps */
        if (t >= t_mouse) { uint8_t r[4] = {0, 3, 0, 0}; kbm_mouse(&e, 0, r, 4, t); t_mouse += MS(8); } /* 125 Hz */
        if (t >= next_frame) {
            KbmFrame f; kbm_frame(&e, t, &f);
            if (t > MS(200)) { int v = f.rx - 128; sum += v; ++n; if (v < *minv) *minv = v; if (v > *maxv) *maxv = v; }
            next_frame += frame_ns;
        }
    }
    return sum / n;
}
static void test_rate_independent_mouse(void) {
    int mn, mx;
    double a = mean_rx_at(60, 16, &mn, &mx);
    double b = mean_rx_at(120, 16, &mn, &mx);
    double c = mean_rx_at(250, 16, &mn, &mx);
    printf("mouse 3 counts/8ms -> mean rx: 60Hz=%.1f 120Hz=%.1f 250Hz=%.1f (250Hz range %d..%d)\n", a, b, c, mn, mx);
    assert(a > 40 && a < 56);           /* ~48: same feel as v0.6 at sens 8 */
    assert(abs((int)(a - c)) <= 4 && abs((int)(b - c)) <= 4);
    assert(mx - mn <= 30);              /* no 0/96 flicker between frames */
    /* stops promptly: after motion ends, stick returns to centre within window */
    KbmEngine e; kbm_init(&e); e.map.smooth_ms = 16;
    uint8_t r[4] = {0, 10, 0, 0}; kbm_mouse(&e, 0, r, 4, MS(10));
    KbmFrame f; kbm_frame(&e, MS(12), &f); assert(f.rx > 128);
    kbm_frame(&e, MS(27), &f); assert(f.rx == 128);
}

static void test_ads_and_pointer(void) {
    KbmConfig c; kbm_config_defaults(&c);
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "requiem");
    assert(e.map.ads_pct == 150);
    uint8_t mv[4] = {0, 2, 0, 0};
    KbmFrame f;
    kbm_mouse(&e, 0, mv, 4, MS(10)); kbm_frame(&e, MS(12), &f);
    int hip = f.rx - 128;
    uint8_t aim[4] = {0x02, 2, 0, 0};                    /* RMB held + same motion */
    kbm_mouse(&e, 0, aim, 4, MS(40)); kbm_frame(&e, MS(42), &f);
    int ads = f.rx - 128;
    assert(f.buttons & KBM_BTN_L2);
    printf("ADS: hip=%d aim=%d (ads_pct=150)\n", hip, ads);
    assert(ads > hip && ads >= hip * 14 / 10);
    /* pointer mode: mouse -> left stick, clicks -> cross/circle, wheel -> RS scroll, RS camera off */
    e.pointer_mode = 1;
    uint8_t click[4] = {0x01, 5, 0, 0};
    kbm_mouse(&e, 0, click, 4, MS(80)); kbm_frame(&e, MS(82), &f);
    assert(f.lx > 128 && f.rx == 128 && f.ry == 128);
    assert((f.buttons & KBM_BTN_CROSS) && !(f.buttons & (KBM_BTN_R2 | KBM_BTN_L2)));
    uint8_t wheel[4] = {0, 0, 0, (uint8_t)-1};
    kbm_mouse(&e, 0, wheel, 4, MS(100)); kbm_frame(&e, MS(105), &f);
    assert(f.ry > 128 && !(f.buttons & KBM_BTN_RIGHT));   /* scrolls, no weapon switch */
    kb(&e, 0, 0x09, 0);                                    /* keyboard still maps (F = cross) */
    kbm_frame(&e, MS(106), &f); assert(f.buttons & KBM_BTN_CROSS);
    e.pointer_mode = 0;
}

static void test_capture(void) {
    KbmConfig c; kbm_config_defaults(&c);
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "re2r");
    kb(&e, 0, 0x15, 0);                 /* R already held: not a new press */
    kbm_capture_arm(&e);
    kb(&e, 0, 0x15, 0x0b);              /* H newly pressed */
    assert(e.captured == 0x0b && !e.capture_armed);
    KbmFrame f; kbm_frame(&e, MS(1), &f);
    assert(f.buttons & KBM_BTN_SQUARE);  /* R still maps */
    assert(!kbm_is_down(&e, 0x0b));      /* captured key suppressed until release */
    kb(&e, 0, 0, 0); kb(&e, 0, 0x0b, 0);
    assert(kbm_is_down(&e, 0x0b));
    kbm_capture_arm(&e);
    uint8_t m[4] = {0x08, 0, 0, 0};      /* MOUSE4 */
    kbm_mouse(&e, 0, m, 4, MS(2));
    assert(e.captured == KBM_KEY_MOUSE4);
}

static void test_config_roundtrip(void) {
    static KbmConfig a, b;
    static char buf[49152], buf2[49152];
    kbm_config_defaults(&a);
    KbmProfile *p = kbm_config_profile(&a, "requiem");
    p->sens = 13; p->invert_y = 1; p->smooth_ms = 25;
    kbm_profile_action(p, "reload")->key[0] = (uint8_t)kbm_key_from_name("T");
    assert(kbm_config_set_title(&a, "PPSA01234", "native") == 0);
    assert(kbm_config_set_title(&a, "CUSA00001", "requiem") == 0);
    assert(kbm_config_set_title(&a, "bad", "native") == -1);
    assert(kbm_config_set_title(&a, "PPSA09999", "nope") == -1);
    a.inject_hz = 120;
    a.idle_exit_min = 45;
    a.open_settings_on_launch = 0;
    assert(a.f12_toggle == 0);
    a.f12_toggle = 1;
    int n = kbm_config_write(&a, buf, sizeof(buf));
    assert(n > 0);
    kbm_config_defaults(&b);
    assert(kbm_config_parse(&b, buf) > 30);
    int n2 = kbm_config_write(&b, buf2, sizeof(buf2));
    assert(n == n2 && !memcmp(buf, buf2, (size_t)n));
    assert(kbm_config_title_is_native(&b, "PPSA01234"));
    assert(!strcmp(kbm_config_profile_for(&b, "CUSA00001")->id, "requiem"));
    assert(!strcmp(kbm_config_profile_for(&b, "PPSA77777")->id, "generic"));   /* unknown game -> default */
    assert(kbm_config_effective_hz(&b) == 120);
    assert(b.idle_exit_min == 45 && b.open_settings_on_launch == 0 && b.f12_toggle == 1);
    b.inject_hz = 0; assert(kbm_config_effective_hz(&b) == 250);
    /* reserved and garbage values are refused, values clamped */
    kbm_config_parse(&b, "[profile.re2r]\nkey.reload=F12,NONE\nsens=999\n[global]\ndefault_profile=zzz\n");
    assert(kbm_profile_action(kbm_config_profile(&b, "re2r"), "reload")->key[0] == 0);
    assert(kbm_config_profile(&b, "re2r")->sens == 50);
    assert(!strcmp(b.default_profile, "generic"));
    /* removal */
    assert(kbm_config_set_title(&b, "PPSA01234", "") == 0 && !kbm_config_title_is_native(&b, "PPSA01234"));
    /* JSON is produced and fits */
    assert(kbm_config_json(&a, "requiem", buf, sizeof(buf)) > 0);
    FILE *fp = fopen("config_test.json", "w"); fputs(buf, fp); fclose(fp);
    char d[64]; assert(!strcmp(kbm_out_describe(KBM_OUT_LS_DOWN | KBM_BTN_CIRCLE, d, sizeof(d)), "LS_DOWN+CIRCLE"));
    assert(kbm_profile_reset(&a, "requiem") == 0 && kbm_config_profile(&a, "requiem")->sens == 8);
}

static void test_launch_hint(void) {
    KbmLaunchHint h;
    assert(kbm_launch_hint_parse("# GTAVI 60 FPS Patch\r\nf12_toggle = 1\nstandby=1\nfrom=GTAVI 60 FPS Patch\nbogus=7\n", &h) == 3);
    assert(h.f12_toggle == 1 && h.standby == 1 && !strcmp(h.from, "GTAVI 60 FPS Patch"));
    assert(kbm_launch_hint_parse("standby=0", &h) == 1 && h.f12_toggle == -1 && h.standby == 0 && !h.from[0]);
    assert(kbm_launch_hint_parse("", &h) == 0 && h.f12_toggle == -1);
    assert(kbm_launch_hint_parse(NULL, &h) == 0);
    /* long / odd values are cut and cleaned, never overflow */
    char big[400]; memset(big, 'x', sizeof(big)); memcpy(big, "from=", 5); big[sizeof(big) - 1] = 0;
    assert(kbm_launch_hint_parse(big, &h) == 1 && strlen(h.from) == sizeof(h.from) - 1);
    assert(kbm_launch_hint_parse("from=a\tb\nf12_toggle=0", &h) == 2 && h.f12_toggle == 0 && !strcmp(h.from, "a?b"));
}

static void test_title_db(void) {
    static KbmConfig c;
    static char buf[16384];
    kbm_config_defaults(&c);
    KbmResolved r;
    /* RE2 (2019) PS5 EU: built-in game profile */
    kbm_config_resolve(&c, "PPSA04289", &r);
    assert(r.info.known && !strcmp(r.p->id, "re2r") && !strcmp(r.source, "game") && !r.native);
    /* Requiem: the Title ID the user's console reported */
    kbm_config_resolve(&c, "PPSA31246", &r);
    assert(!strcmp(r.p->id, "requiem") && strstr(r.info.name, "equiem"));
    /* RE4 2016 PS4 port shares the name with the remake -> override to the template */
    kbm_config_resolve(&c, "CUSA04885", &r);
    assert(r.info.known && !strcmp(r.p->id, "tps") && !strcmp(r.source, "template"));
    kbm_config_resolve(&c, "PPSA07412", &r);
    assert(!strcmp(r.p->id, "re4_remake"));
    /* Fortnite: native KB+M on PS5 -> only a suggestion unless auto_native */
    kbm_config_resolve(&c, "PPSA01923", &r);
    assert(r.info.known && r.native_suggested && !r.native);
    c.auto_native = 1;
    kbm_config_resolve(&c, "PPSA01923", &r);
    assert(r.native && !strcmp(r.source, "auto_native"));
    c.auto_native = 0;
    /* user rule beats everything; "auto" removes it */
    assert(kbm_config_set_title(&c, "PPSA04289", "generic") == 0);
    kbm_config_resolve(&c, "PPSA04289", &r);
    assert(!strcmp(r.p->id, "generic") && !strcmp(r.source, "rule"));
    assert(kbm_config_set_title(&c, "PPSA01923", "native") == 0);
    kbm_config_resolve(&c, "PPSA01923", &r);
    assert(r.native && !r.native_suggested && !strcmp(r.source, "native"));
    assert(kbm_config_set_title(&c, "PPSA04289", "auto") == 0);
    kbm_config_resolve(&c, "PPSA04289", &r);
    assert(!strcmp(r.source, "game"));
    /* unknown / empty */
    kbm_config_resolve(&c, "PPSA00000", &r);
    assert(!r.info.known && !strcmp(r.source, "default") && !strcmp(r.p->id, "generic"));
    kbm_config_resolve(&c, "", &r);
    assert(!strcmp(r.source, "menu") && !strcmp(r.p->id, "ps_menu"));
    /* every built-in: has move + PS actions, no reserved keys, at most 32 actions */
    for (int i = 0; i < c.n_profiles; ++i) {
        const KbmProfile *p = &c.p[i];
        assert(p->n > 0 && p->n <= KBM_MAX_ACTIONS);
        int ps = 0;
        for (int a = 0; a < p->n; ++a) {
            for (int s = 0; s < 2; ++s) assert(!kbm_key_reserved(p->a[a].key[s]));
            if (!strcmp(p->a[a].id, "ps")) ps = 1;
        }
        assert(ps);
        assert(!kbm_profile_modified(p));
        assert(kbm_profile_json(p, buf, sizeof(buf)) > 0);
    }
    /* Elden Ring uses the arrows for the D-pad on PC: they must not also move the stick */
    {
        KbmMapping m; kbm_profile_to_mapping(kbm_config_profile(&c, "elden_ring"), &m);
        assert(m.out[kbm_key_from_name("UP")] == KBM_BTN_UP && m.out[kbm_key_from_name("W")] == KBM_OUT_LS_UP);
        kbm_profile_to_mapping(kbm_config_profile(&c, "re2r"), &m);
        assert(m.out[kbm_key_from_name("UP")] == KBM_OUT_LS_UP);
    }
    /* untouched config stores no profile sections */
    static char ini[4096];
    kbm_config_defaults(&c);
    assert(kbm_config_write(&c, ini, sizeof(ini)) > 0 && !strstr(ini, "[profile."));
    /* a v0.7 config.ini keeps working (same profile/action ids) */
    kbm_config_defaults(&c);
    int ap = kbm_config_parse(&c, "[global]\ndefault_profile=requiem\nnative_switch=1\n[titles]\nPPSA31246=requiem\n"
                                  "[profile.re2r]\nsens=12\nads_pct=100\nkey.run=LSHIFT,NONE\nkey.reload=T,NONE\nkey.ps=LGUI,RGUI\n");
    assert(ap == 8);
    assert(!strcmp(c.default_profile, "requiem"));
    assert(kbm_config_profile(&c, "re2r")->sens == 12 && kbm_profile_modified(kbm_config_profile(&c, "re2r")));
    assert(kbm_profile_action(kbm_config_profile(&c, "re2r"), "reload")->key[0] == kbm_key_from_name("T"));
    kbm_config_resolve(&c, "PPSA31246", &r);
    assert(!strcmp(r.p->id, "requiem") && !strcmp(r.source, "rule"));
    /* language: system id mapping, config override, INI, English labels */
    assert(kbm_lang_from_system(3) == KBM_LANG_ES && kbm_lang_from_system(20) == KBM_LANG_ES);
    assert(kbm_lang_from_system(1) == KBM_LANG_EN && kbm_lang_from_system(18) == KBM_LANG_EN);
    assert(kbm_lang_from_system(-1) == KBM_LANG_AUTO);
    kbm_config_defaults(&c);
    assert(kbm_lang_effective(&c, KBM_LANG_ES) == KBM_LANG_ES && kbm_lang_effective(&c, KBM_LANG_AUTO) == KBM_LANG_EN);
    kbm_config_parse(&c, "[global]\nlang=en\n");
    assert(c.lang == KBM_LANG_EN && kbm_lang_effective(&c, KBM_LANG_ES) == KBM_LANG_EN);
    assert(kbm_config_write(&c, ini, sizeof(ini)) > 0 && strstr(ini, "lang=en\n"));
    kbm_config_parse(&c, "[global]\nlang=auto\n");
    assert(c.lang == KBM_LANG_AUTO);
    assert(!strcmp(kbm_config_profile(&c, "generic")->name_en, "Generic (all buttons)"));
    assert(!strcmp(kbm_profile_action(kbm_config_profile(&c, "re2r"), "reload")->label_en, "Reload"));
    for (int i = 0; i < c.n_profiles; ++i)
        for (int a = 0; a < c.p[i].n; ++a) assert(c.p[i].a[a].label && c.p[i].a[a].label_en && *c.p[i].a[a].label_en);
    printf("title db: %d built-in profiles OK\n", c.n_profiles);
}

/* GTA Trilogy DE: on-foot and vehicle layers, switched by F (enter/exit) or B */
static void test_vehicle_layers(void) {
    static KbmConfig c;
    kbm_config_defaults(&c);
    KbmResolved r;
    kbm_config_resolve(&c, "PPSA03525", &r);               /* San Andreas DE (EU) */
    assert(!strcmp(r.p->id, "gta_trilogy_de") && !strcmp(r.source, "game"));
    kbm_config_resolve(&c, "PPSA03531", &r);               /* Vice City DE (EU) */
    assert(!strcmp(r.p->id, "gta_trilogy_de"));
    kbm_config_resolve(&c, "CUSA26613", &r);               /* GTA III DE (PS4, EU) */
    assert(!strcmp(r.p->id, "gta_trilogy_de"));
    assert(kbm_profile_has_layers(r.p));
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "gta_trilogy_de");
    assert(e.map.has_layers && e.layer == KBM_LAYER_FOOT);
    const uint8_t W = 0x1a, F = 0x09, B = 0x05, SPACE = 0x2c, A = 0x04;
    KbmFrame f;
    kb(&e, 0, W, 0); kbm_frame(&e, 1, &f);                 /* on foot: W walks */
    assert(f.ly < 128 && !(f.buttons & KBM_BTN_R2));
    kb(&e, 0x02, 0, 0); kbm_frame(&e, 2, &f);
    assert(f.buttons & KBM_BTN_CROSS);                     /* Shift = sprint (DE PC keys) */
    kb(&e, 0, SPACE, 0); kbm_frame(&e, 2, &f);
    assert(f.buttons & KBM_BTN_SQUARE);                    /* Space = jump */
    kb(&e, 0, F, 0); kbm_frame(&e, 3, &f);                 /* enter vehicle */
    assert((f.buttons & KBM_BTN_TRIANGLE) && e.layer == KBM_LAYER_VEHICLE);
    kb(&e, 0, 0, 0);
    kb(&e, 0, W, A); kbm_frame(&e, 4, &f);                 /* car: W accelerates, A still steers */
    assert((f.buttons & KBM_BTN_R2) && f.r2 == 255 && f.ly == 128 && f.lx < 128);
    kb(&e, 0, SPACE, 0); kbm_frame(&e, 5, &f);
    assert(f.buttons == KBM_BTN_R1);                       /* handbrake, not jump */
    kb(&e, 0, 0x16, 0); kbm_frame(&e, 5, &f);
    assert(f.buttons == KBM_BTN_L2 && f.ly == 128);        /* S brakes (no weapon wheel, no stick) */
    kb(&e, 0, 0x2b, 0); kbm_frame(&e, 5, &f);
    assert(f.buttons == KBM_BTN_RIGHT);                    /* Tab = radio in the car */
    kb(&e, 0, 0, 0);
    uint8_t m2[4] = {2, 0, 0, 0}; kbm_mouse(&e, 0, m2, 4, 6); kbm_frame(&e, 6, &f);
    assert(!(f.buttons & KBM_BTN_L2));                     /* right click does nothing in the car */
    uint8_t m0[4] = {0, 0, 0, 0}; kbm_mouse(&e, 0, m0, 4, 7);
    kb(&e, 0, F, 0); kb(&e, 0, 0, 0);                      /* exit vehicle */
    assert(e.layer == KBM_LAYER_FOOT);
    /* B cycles on foot -> car -> bike -> aircraft -> on foot */
    assert(e.map.layers == (KBM_LAYER_BIT(KBM_LAYER_VEHICLE) | KBM_LAYER_BIT(KBM_LAYER_BIKE) | KBM_LAYER_BIT(KBM_LAYER_AIR)));
    kb(&e, 0, B, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_VEHICLE);
    kb(&e, 0, B, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_BIKE);
    kb(&e, 0, W, 0); kbm_frame(&e, 20, &f); assert(f.buttons == KBM_BTN_CROSS && f.ly == 128);   /* pedal */
    kb(&e, 0x02, 0, 0); kbm_frame(&e, 21, &f); assert(f.buttons == KBM_BTN_L1);                 /* bunny hop */
    kb(&e, 0, 0, 0);
    kb(&e, 0, B, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_AIR);
    kb(&e, 0, W, 0x52); kbm_frame(&e, 22, &f);                                                  /* W + arrow up */
    assert((f.buttons & KBM_BTN_R2) && f.ly < 128);                                             /* climb + pitch */
    kb(&e, 0, 0x14, 0); kbm_frame(&e, 23, &f); assert(f.buttons == KBM_BTN_L1);                 /* Q = rudder left */
    kb(&e, 0, 0, 0);
    kb(&e, 0, F, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_FOOT);                         /* F out of any vehicle */
    kb(&e, 0, B, 0); kb(&e, 0, 0, 0); kb(&e, 0, B, 0); kb(&e, 0, 0, 0);
    kb(&e, 0, B, 0); kb(&e, 0, 0, 0); kb(&e, 0, B, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_FOOT);
    kbm_set_layer(&e, KBM_LAYER_AIR); assert(e.layer == KBM_LAYER_AIR);
    kbm_set_layer(&e, KBM_LAYER_BOTH); assert(e.layer == KBM_LAYER_FOOT);
    /* the mode key also works with the browser cursor on (it follows the Triangle press) */
    e.pointer_mode = 1; kb(&e, 0, F, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_VEHICLE);
    kb(&e, 0, F, 0); kb(&e, 0, 0, 0); assert(e.layer == KBM_LAYER_FOOT);
    e.pointer_mode = 0;
    /* Classic scheme variant: same keys, classic buttons */
    {
        KbmEngine k; kbm_init(&k); load_profile(&k, &c, "gta_trilogy_classic");
        kb(&k, 0, F, 0); kb(&k, 0, 0, 0); assert(k.layer == KBM_LAYER_VEHICLE);
        kb(&k, 0, W, 0); kbm_frame(&k, 9, &f); assert(f.buttons == KBM_BTN_CROSS);   /* accelerate = Cross */
        kb(&k, 0, 0x16, 0); kbm_frame(&k, 9, &f); assert(f.buttons == KBM_BTN_SQUARE); /* brake = Square */
        kb(&k, 0, 0, 0);
    }
    /* GTA VI: GTA V keys, GTA VI Default-scheme buttons; every regional Title ID picks it */
    {
        const char *tids[] = { "PPSA01547", "PPSA38500", "PPSA29660" };
        for (int t = 0; t < 3; ++t) {
            KbmResolved r6; kbm_config_resolve(&c, tids[t], &r6);
            assert(!strcmp(r6.p->id, "gta6") && !strcmp(r6.source, "game") && !strcmp(r6.info.name, "Grand Theft Auto VI"));
        }
        KbmEngine s; kbm_init(&s); load_profile(&s, &c, "gta6");
        assert(s.map.layers == (KBM_LAYER_BIT(KBM_LAYER_VEHICLE) | KBM_LAYER_BIT(KBM_LAYER_BIKE) | KBM_LAYER_BIT(KBM_LAYER_AIR)));
        kb(&s, 0, 0x2c, 0); kbm_frame(&s, 1, &f); assert(f.buttons == KBM_BTN_CROSS);                  /* Space: jump */
        kb(&s, 0x02, 0, 0); kbm_frame(&s, 2, &f); assert(f.buttons == KBM_BTN_L3);               /* Shift: run */
        kb(&s, 0, 0, 0);
        kb(&s, 0, F, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_VEHICLE);
        kb(&s, 0, W, 0); kbm_frame(&s, 3, &f); assert(f.buttons == KBM_BTN_R2 && f.ly == 128);         /* accelerate */
        kb(&s, 0, 0x2c, 0); kbm_frame(&s, 4, &f); assert(f.buttons == KBM_BTN_CROSS);                  /* handbrake */
        kb(&s, 0, 0, 0);
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_BIKE);
        kb(&s, 0, 0x2c, 0); kbm_frame(&s, 5, &f); assert(f.buttons == KBM_BTN_CIRCLE);                 /* bunnyhop */
        kb(&s, 0, 0, 0);
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_AIR);
        kb(&s, 0, A, 0); kbm_frame(&s, 6, &f); assert(f.buttons == KBM_BTN_SQUARE && f.lx == 128);     /* rudder left */
        kb(&s, 0, 0, 0);
        kb(&s, 0, F, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_FOOT);
        kb(&s, 0, 0x19, 0); kbm_frame(&s, 7, &f); assert(f.buttons == (KBM_BTN_L3 | KBM_BTN_R3));      /* V: focus mode */
        kb(&s, 0, 0, 0);
        /* the game drives the layer (kbm_gta6): F still presses Triangle but doesn't switch,
         * B cycles car -> bike -> air -> car only inside a vehicle */
        s.auto_layer = 1;
        kb(&s, 0, F, 0); kbm_frame(&s, 8, &f); assert(f.buttons == KBM_BTN_TRIANGLE && s.layer == KBM_LAYER_FOOT);
        kb(&s, 0, 0, 0);
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_FOOT);
        kbm_set_layer(&s, KBM_LAYER_VEHICLE); s.in_vehicle = 1;
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_BIKE);
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_AIR);
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_FOOT);      /* wheelchair: on-foot keys (issue #2) */
        kb(&s, 0, B, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_VEHICLE);
        kb(&s, 0, F, 0); kb(&s, 0, 0, 0); assert(s.layer == KBM_LAYER_VEHICLE);
        s.auto_layer = 0; s.in_vehicle = 0;
        assert(kbm_key_reserved(KBM_KEY_F7) && kbm_key_reserved(KBM_KEY_F6));
        /* mod menu / VI-Patch combos: both buttons on the same frame */
        kb(&s, 0, 0x3a, 0); kbm_frame(&s, 9, &f); assert(f.buttons == (KBM_BTN_R3 | KBM_BTN_RIGHT));    /* F1 */
        kb(&s, 0, 0, 0);
        kb(&s, 0, 0x3e, 0); kbm_frame(&s, 10, &f); assert(f.buttons == (KBM_BTN_L3 | KBM_BTN_SQUARE)); /* F5 */
        kb(&s, 0, 0, 0);
        /* vehicle classes learned with B are saved and read back */
        const char *lp = "gta6_vehicles_test.txt";
        remove(lp);
        gta6_learn_layer(0x0a2df1d8, KBM_LAYER_BIKE);
        gta6_learn_layer(0x0a2e0000, KBM_LAYER_AIR);
        gta6_learn_layer(0x0a2e0000, KBM_LAYER_VEHICLE);    /* changed its mind */
        gta6_learn_layer(0x0a2e1000, KBM_LAYER_FOOT);       /* wheelchair: on-foot keys (issue #2) */
        gta6_learn_layer(0x0a2e2000, KBM_LAYER_BOTH);       /* never stored */
        gta6_save_learned_if_dirty(lp);
        gta6_learn_layer(0x0a2df1d8, KBM_LAYER_AIR);        /* not saved: reload drops it */
        gta6_load_learned(lp);
        assert(gta6_test_learned(0x0a2df1d8) == KBM_LAYER_BIKE && gta6_test_learned(0x0a2e0000) == KBM_LAYER_VEHICLE);
        assert(gta6_test_learned(0x0a2e1000) == KBM_LAYER_FOOT && gta6_test_learned(0x0a2e2000) == -1 && gta6_test_learned(0x1234) == -1);
        remove(lp);
        Gta6Info gi; gta6_poll(0, 1, 1); gta6_info(&gi);
        assert(gi.state == GTA6_ST_WAITING && gi.in_vehicle == -1 && !strcmp(gta6_state_name(GTA6_ST_BLOCKED), "blocked"));
    }
    /* GTA V: same idea, PC-style driving */
    {
        KbmEngine v; kbm_init(&v); load_profile(&v, &c, "gta5");
        assert(v.map.has_layers);
        const uint8_t LSHIFT_MOD = 0x02;                   /* left shift in the modifier byte */
        kb(&v, 0, W, 0); kbm_frame(&v, 1, &f); assert(f.ly < 128 && !(f.buttons & KBM_BTN_R2));
        kb(&v, 0, F, 0); kb(&v, 0, 0, 0); assert(v.layer == KBM_LAYER_VEHICLE);
        kb(&v, 0, W, 0); kbm_frame(&v, 2, &f); assert((f.buttons & KBM_BTN_R2) && f.ly == 128);
        kb(&v, 0, SPACE, 0); kbm_frame(&v, 3, &f); assert(f.buttons == KBM_BTN_R1);   /* handbrake */
        kb(&v, LSHIFT_MOD, 0, 0); kbm_frame(&v, 4, &f); assert(f.buttons == 0);        /* no sprint in a car */
        kb(&v, 0, 0, 0);
        uint8_t both[4] = {3, 0, 0, 0}; kbm_mouse(&v, 0, both, 4, 5); kbm_frame(&v, 5, &f);
        assert((f.buttons & KBM_BTN_L1) && (f.buttons & KBM_BTN_R1) && !(f.buttons & (KBM_BTN_L2 | KBM_BTN_R2)));  /* drive-by */
        uint8_t none[4] = {0, 0, 0, 0}; kbm_mouse(&v, 0, none, 4, 6);
        kb(&v, 0, F, 0); kb(&v, 0, 0, 0); assert(v.layer == KBM_LAYER_FOOT);
        kbm_mouse(&v, 0, both, 4, 7); kbm_frame(&v, 7, &f);
        assert((f.buttons & KBM_BTN_R2) && (f.buttons & KBM_BTN_L2));                  /* on foot: aim + fire */
        kbm_mouse(&v, 0, none, 4, 8);
        /* v0.12: B cycles on foot -> car -> bike -> air; F always exits to on foot */
        assert(v.map.layers == (KBM_LAYER_BIT(KBM_LAYER_VEHICLE) | KBM_LAYER_BIT(KBM_LAYER_BIKE) | KBM_LAYER_BIT(KBM_LAYER_AIR)));
        kb(&v, 0, B, 0); kb(&v, 0, 0, 0); kb(&v, 0, B, 0); kb(&v, 0, 0, 0); assert(v.layer == KBM_LAYER_BIKE);
        kb(&v, 0, W, 0); kbm_frame(&v, 9, &f); assert(f.buttons == KBM_BTN_CROSS && f.ly == 128);     /* pedal */
        kb(&v, 0, 0x39, 0); kbm_frame(&v, 10, &f); assert(f.buttons == KBM_BTN_CROSS);                 /* Caps Lock pedals too */
        kb(&v, 0, 0, 0); kb(&v, LSHIFT_MOD, 0, 0); kbm_frame(&v, 11, &f); assert(f.ly < 128 && !f.buttons); /* lean forward */
        kb(&v, 0, B, 0); kb(&v, 0, 0, 0); assert(v.layer == KBM_LAYER_AIR);
        kb(&v, 0, W, 0); kbm_frame(&v, 12, &f); assert(f.buttons == KBM_BTN_R2 && f.ly == 128);        /* throttle */
        kb(&v, 0, A, 0); kbm_frame(&v, 13, &f); assert(f.buttons == KBM_BTN_L1 && f.lx == 128);        /* rudder, not roll */
        kb(&v, 0, 0x5c, 0); kbm_frame(&v, 14, &f); assert(f.lx < 128 && !f.buttons);                   /* numpad 4: roll left */
        kb(&v, 0, 0x0a, 0); kbm_frame(&v, 15, &f); assert(f.buttons == KBM_BTN_L3);                    /* G: landing gear */
        kb(&v, 0, 0, 0);
        kb(&v, 0, F, 0); kb(&v, 0, 0, 0); assert(v.layer == KBM_LAYER_FOOT);
        kb(&v, 0, 0x39, 0); kbm_frame(&v, 16, &f); assert(f.buttons == (KBM_BTN_L3 | KBM_BTN_R3));     /* Caps Lock on foot: special */
        kb(&v, 0, 0, 0);
    }
    /* profiles without vehicle actions never switch */
    KbmEngine g; kbm_init(&g); load_profile(&g, &c, "re2r");
    assert(!g.map.has_layers); kbm_set_layer(&g, KBM_LAYER_VEHICLE); assert(g.layer == KBM_LAYER_FOOT);
}

/* No game running: PS5 menu profile, keys and mouse move the D-pad */
static void test_ps_menu(void) {
    static KbmConfig c;
    kbm_config_defaults(&c);
    KbmResolved r;
    kbm_config_resolve(&c, "", &r);
    assert(!strcmp(r.p->id, "ps_menu") && !strcmp(r.source, "menu"));
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "ps_menu");
    assert(e.map.mouse_dpad && e.map.pointer_sens == 10);
    KbmFrame f;
    const uint8_t W = 0x1a, UP = 0x52, ENTER = 0x28, F = 0x09, E = 0x08, SPACE = 0x2c, ESC = 0x29;
    kb(&e, 0, W, 0); kbm_frame(&e, 1, &f); assert(f.buttons == KBM_BTN_UP && f.lx == 128 && f.ly == 128);
    kb(&e, 0, UP, 0); kbm_frame(&e, 2, &f); assert(f.buttons == KBM_BTN_UP);
    kb(&e, 0, ENTER, 0); kbm_frame(&e, 3, &f); assert(f.buttons == KBM_BTN_CROSS);
    kb(&e, 0, F, 0); kbm_frame(&e, 4, &f); assert(f.buttons == KBM_BTN_CROSS);
    kb(&e, 0, E, 0); kbm_frame(&e, 5, &f); assert(f.buttons == KBM_BTN_CROSS);
    kb(&e, 0, SPACE, 0); kbm_frame(&e, 6, &f); assert(f.buttons == KBM_BTN_OPTIONS);
    kb(&e, 0, ESC, 0); kbm_frame(&e, 7, &f); assert(f.buttons == KBM_BTN_CIRCLE);
    kb(&e, 0, 0, 0);
    /* mouse: 120 counts right (default speed) = one D-pad step, no camera */
    const uint64_t MS = 1000000ull;
    uint64_t t = 1000 * MS;
    for (int i = 0; i < 13; ++i) { uint8_t m[4] = {0, 10, 0, 0}; kbm_mouse(&e, 0, m, 4, t + i * MS); }
    t += 13 * MS;
    kbm_frame(&e, t, &f); assert(f.buttons == KBM_BTN_RIGHT && f.rx == 128 && f.ry == 128);
    kbm_frame(&e, t + 70 * MS, &f); assert(f.buttons == 0);         /* released after 60 ms */
    kbm_frame(&e, t + 120 * MS, &f); assert(f.buttons == 0);        /* only 10 counts left */
    for (int i = 0; i < 30; ++i) { uint8_t m[4] = {0, 0, (uint8_t)(int8_t)-10, 0}; kbm_mouse(&e, 0, m, 4, t + (130 + i) * MS); }
    kbm_frame(&e, t + 160 * MS, &f); assert(f.buttons == KBM_BTN_UP);   /* vertical swipe: up */
    kbm_frame(&e, t + 900 * MS, &f); assert(f.buttons == 0);        /* idle: leftover dropped */
    uint8_t click[4] = {1, 0, 0, 0}; kbm_mouse(&e, 0, click, 4, t + 901 * MS);
    kbm_frame(&e, t + 902 * MS, &f); assert(f.buttons & KBM_BTN_CROSS);   /* left click selects */
    /* PS key presses are counted (the bridge switches game <-> menu profile on them) */
    {
        KbmEngine g; kbm_init(&g); load_profile(&g, &c, "gta5");
        kb(&g, 0x08, 0, 0); kb(&g, 0, 0, 0);                 /* left Windows (modifier bit 3) */
        assert(g.ps_presses == 1);
        kb(&g, 0x08, 0, 0); kbm_frame(&g, 1, &f); assert(f.buttons & KBM_BTN_PS); kb(&g, 0, 0, 0);
        assert(g.ps_presses == 2);
        g.pointer_mode = 1; kb(&g, 0x08, 0, 0); kb(&g, 0, 0, 0);
        assert(g.ps_presses == 2);                           /* browser (pointer mode): not counted */
    }
    /* a game profile keeps the mouse on the camera */
    kbm_config_resolve(&c, "PPSA04289", &r);
    assert(!strcmp(r.p->id, "re2r"));
}

/* Stick shaping: radial dead-zone jump, small-movement boost, dead-zone finder */
static void test_stick_shaping(void) {
    static KbmConfig c;
    kbm_config_defaults(&c);
    const uint64_t MS = 1000000ull;
    KbmFrame f;
    /* the same slow mouse motion with dz 0 / curve 0, then dz 30 / curve 50 */
    int out[3];
    for (int k = 0; k < 3; ++k) {
        KbmEngine e; kbm_init(&e); load_profile(&e, &c, "requiem");
        e.map.deadzone = k ? 30 : 0; e.map.curve = k == 2 ? 50 : 0;
        uint64_t t = 1000 * MS;
        for (int i = 0; i < 8; ++i) { uint8_t m[4] = {0, 1, 0, 0}; kbm_mouse(&e, 0, m, 4, t + i * 2 * MS); }
        kbm_frame(&e, t + 16 * MS, &f);
        out[k] = f.rx - 128;
        assert(f.ry == 128);                               /* pure X stays pure X (radial) */
    }
    printf("slow mouse -> rx: linear=%d deadzone30=%d deadzone30+curve50=%d\n", out[0], out[1], out[2]);
    assert(out[0] > 0 && out[1] >= 30 + out[0] * 97 / 127 - 1 && out[2] > out[1]);
    /* diagonal: radial saturation keeps the direction */
    {
        KbmEngine e; kbm_init(&e); load_profile(&e, &c, "requiem");
        e.map.deadzone = 20;
        uint64_t t = 1000 * MS;
        for (int i = 0; i < 8; ++i) { uint8_t m[4] = {0, 60, 60, 0}; kbm_mouse(&e, 0, m, 4, t + i * 2 * MS); }
        kbm_frame(&e, t + 16 * MS, &f);
        int x = f.rx - 128, y = f.ry - 128;
        assert(x > 80 && y > 80 && (x - y) < 3 && (y - x) < 3 && x * x + y * y <= 128 * 128);
    }
    /* dead-zone finder: ramp on the right stick, click stops it */
    {
        KbmEngine e; kbm_init(&e); load_profile(&e, &c, "requiem");
        uint64_t t = 5000 * MS;
        kbm_calib_start(&e, t);
        kbm_frame(&e, t + 600 * MS, &f); assert(f.rx == 128 + 10 && f.ry == 128);
        uint8_t m[4] = {0, 50, 0, 0}; kbm_mouse(&e, 0, m, 4, t + 1200 * MS);   /* mouse motion ignored */
        kbm_frame(&e, t + 1500 * MS, &f); assert(f.rx == 128 + 25);
        uint8_t click[4] = {1, 0, 0, 0}; kbm_mouse(&e, 0, click, 4, t + 1510 * MS);
        assert(!e.calib_active && e.calib_result == 25 - KBM_CALIB_REACTION);
        kbm_frame(&e, t + 1520 * MS, &f); assert(!(f.buttons & KBM_BTN_R2));     /* the click didn't fire */
        uint8_t up[4] = {0, 0, 0, 0}; kbm_mouse(&e, 0, up, 4, t + 1530 * MS);
        kbm_calib_start(&e, t + 2000 * MS);                                      /* Esc cancels */
        kb(&e, 0, 0x29, 0); assert(e.calib_result == -2); kb(&e, 0, 0, 0);
        kbm_calib_start(&e, t + 3000 * MS);                                      /* nothing pressed */
        kbm_frame(&e, t + 3000 * MS + (KBM_CALIB_MAX + 2) * KBM_CALIB_STEP_NS, &f);
        assert(!e.calib_active && e.calib_result == -3);
    }
}

static void test_usb_descriptor_parser(void) {
    const uint8_t composite[] = {
      9,2,59,0,2,1,0,0x80,50,
      9,4,0,0,1,3,1,1,0, 9,0x21,0x11,0x01,0,1,0x22,50,0, 7,5,0x81,0x03,8,0,10,
      9,4,1,0,1,3,1,2,0, 9,0x21,0x11,0x01,0,1,0x22,50,0, 7,5,0x82,0x03,4,0,10
    };
    HidBootLayout l;
    assert(hid_boot_find(composite, sizeof(composite), &l));
    assert(l.keyboard_iface==0 && l.keyboard_ep==0x81 && l.mouse_iface==1 && l.mouse_ep==0x82);
    uint8_t malformed[] = {9,2,9,0,1,1,0,0,50, 0,4};
    assert(!hid_boot_find(malformed,sizeof(malformed),&l));
}


static void same_mapping(const KbmProfile *a, const KbmProfile *b) {
    static KbmMapping ma, mb;
    kbm_profile_to_mapping(a, &ma); kbm_profile_to_mapping(b, &mb);
    assert(!memcmp(ma.out, mb.out, sizeof(ma.out)) && !memcmp(ma.out_veh, mb.out_veh, sizeof(ma.out_veh)));
    assert(!memcmp(ma.out_bike, mb.out_bike, sizeof(ma.out_bike)) && !memcmp(ma.out_air, mb.out_air, sizeof(ma.out_air)));
    assert(ma.layers == mb.layers && ma.mouse_dpad == mb.mouse_dpad && ma.sens == mb.sens && ma.ads_pct == mb.ads_pct);
}

static void test_custom_profiles(void) {
    static KbmConfig c, d;
    static char buf[40 * 1024], ini[65536];
    char err[128];
    kbm_config_defaults(&c);
    /* every built-in survives export -> import unchanged */
    for (int i = 0; i < c.n_profiles; ++i) {
        kbm_config_defaults(&d);
        int n = kbm_profile_export(&c, &c.p[i], buf, sizeof(buf));
        assert(n > 0);
        int idx = kbm_custom_load(&d, buf, (size_t)n, err, sizeof(err));
        if (idx != i) { fprintf(stderr, "%s: %s\n", c.p[i].id, err); assert(0); }
        const KbmProfile *q = &d.p[idx];
        assert(q->custom && q->builtin == i && q->n == c.p[i].n && q->kind == c.p[i].kind && !kbm_profile_modified(q));
        assert(!strcmp(q->name_en, c.p[i].name_en) && !strcmp(q->a[1].label_en, c.p[i].a[1].label_en) && !strcmp(q->tips, c.p[i].tips));
        same_mapping(q, &c.p[i]);
        assert(d.n_profiles == c.n_profiles);
    }
    /* a new profile from scratch: movement + PS added, Title ID picks it */
    kbm_config_defaults(&d);
    const char *mine = "\xEF\xBB\xBF{ \"id\": \"my_game\", \"name\": \"Mi juego \\u00e1\", \"title_ids\": [\"ppsa99999\"],\n"
        " \"sens\": 20, \"unknown\": {\"x\": [1, 2, {\"y\": null}]},\n"
        " \"actions\": [ {\"label\": \"Saltar\", \"ps5\": \"CROSS\", \"pc\": [\"SPACE\"]},\n"
        "              {\"id\": \"aim\", \"label\": \"Apuntar\", \"label_en\": \"Aim\", \"ps5\": \"L2\", \"pc\": [\"MOUSE2\", \"\"]},\n"
        "              {\"id\": \"drive\", \"label\": \"Acelerar\", \"ps5\": \"R2\", \"pc\": [\"W\"], \"layer\": \"vehicle\"},\n"
        "              {\"id\": \"mode\", \"label\": \"Modo\", \"ps5\": \"TRIANGLE+MODE\", \"pc\": \"F\", \"layer\": \"both\"} ] }";
    int idx = kbm_custom_load(&d, mine, strlen(mine), err, sizeof(err));
    if (idx < 0) { fprintf(stderr, "%s\n", err); assert(0); }
    KbmProfile *p = &d.p[idx];
    assert(idx == c.n_profiles && p->builtin == -1 && p->custom && p->n == 4 + 4 + 1 && p->sens == 20);
    assert(!strcmp(p->name, "Mi juego \xc3\xa1") && !strcmp(p->name_en, p->name));
    assert(!strcmp(p->a[0].id, "move_up") && p->a[0].key[0] == KBM_KEY_W && p->a[0].key[1] == KBM_KEY_UP);
    assert(!strcmp(p->a[4].id, "a1") && !strcmp(p->a[5].label_en, "Aim") && !strcmp(p->a[8].id, "ps"));
    assert(p->a[7].out == (KBM_BTN_TRIANGLE | KBM_OUT_MODE_TOGGLE) && p->a[6].layer == KBM_LAYER_VEHICLE);
    assert(kbm_profile_has_layers(p) == (int)KBM_LAYER_BIT(KBM_LAYER_VEHICLE));
    KbmResolved r;
    kbm_config_resolve(&d, "PPSA99999", &r);
    assert(r.p == p && !strcmp(r.source, "custom"));
    assert(kbm_config_set_title(&d, "PPSA99999", "generic") == 0);
    kbm_config_resolve(&d, "PPSA99999", &r);
    assert(!strcmp(r.p->id, "generic") && !strcmp(r.source, "rule") && r.auto_p == p);
    assert(kbm_config_set_title(&d, "PPSA11111", "my_game") == 0);
    /* INI tweaks apply on top of the custom file; export carries the current keys + Title IDs */
    kbm_profile_action(p, "aim")->key[1] = KBM_KEY_MOUSE4;
    assert(kbm_profile_modified(p));
    int il = kbm_config_write(&d, ini, sizeof(ini));
    assert(il > 0 && strstr(ini, "[profile.my_game]") && strstr(ini, "PPSA11111=my_game"));
    int n = kbm_profile_export(&d, p, buf, sizeof(buf));
    assert(n > 0 && strstr(buf, "\"title_ids\": [\"PPSA99999\", \"PPSA11111\"]") && strstr(buf, "\"pc\": [\"MOUSE2\", \"MOUSE4\"]"));
    static char file[40 * 1024];
    kbm_profile_reset(&d, "my_game");
    n = kbm_profile_export(&d, p, file, sizeof(file));          /* what the import saved */
    static KbmConfig e;
    kbm_config_defaults(&e);
    assert(kbm_custom_load(&e, file, (size_t)n, err, sizeof(err)) >= 0);
    kbm_config_parse(&e, ini);
    assert(kbm_config_profile(&e, "my_game")->a[5].key[1] == KBM_KEY_MOUSE4 && !strcmp(kbm_config_title_target(&e, "PPSA11111"), "my_game"));
    /* errors */
    const char *bad[][2] = {
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\",\"pc\":[\"NOPE\"]}]}", "unknown key"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\",\"pc\":[\"F10\"]}]}", "reserved"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROS\",\"pc\":[\"E\"]}]}", "unknown PS5 button"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\",\"pc\":[\"E\"]},{\"ps5\":\"CIRCLE\",\"pc\":[\"E\"],\"layer\":\"both\"}]}", "same mode"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\",\"pc\":[\"E\"],\"layer\":\"boat\"}]}", "layer"},
        {"{\"actions\":[{\"ps5\":\"CROSS\"}]}", "missing"},
        {"{\"id\":\"Bad Id\",\"actions\":[{\"ps5\":\"CROSS\"}]}", "id must"},
        {"{\"id\":\"x\",\"title_ids\":[\"PPSA1\"],\"actions\":[{\"ps5\":\"CROSS\"}]}", "Title ID"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\"}", "expected"},
        {"{\"id\":\"x\",\"actions\":[]}", "no actions"},
        {"not json", "expected an object"},
        {"{\"id\":\"x\",\"actions\":[{\"ps5\":\"CROSS\"}]} trailing", "extra data"},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        int before = e.n_profiles;
        assert(kbm_custom_load(&e, bad[i][0], strlen(bad[i][0]), err, sizeof(err)) == -1);
        if (!strstr(err, bad[i][1])) { fprintf(stderr, "case %zu: '%s'\n", i, err); assert(0); }
        assert(e.n_profiles == before);
    }
    /* the same key in different modes is fine (W walks on foot, accelerates in the car) */
    const char *ok2 = "{\"id\":\"x2\",\"actions\":[{\"ps5\":\"CROSS\",\"pc\":[\"E\"]},{\"ps5\":\"CIRCLE\",\"pc\":[\"E\"],\"layer\":\"vehicle\"}]}";
    assert(kbm_custom_load(&e, ok2, strlen(ok2), err, sizeof(err)) >= 0);
    /* re-importing many times doesn't run out of text space */
    for (int i = 0; i < 300; ++i) assert(kbm_custom_load(&d, file, (size_t)n, err, sizeof(err)) == idx);
    size_t pool = d.pool_len;
    for (int i = 0; i < 50; ++i) kbm_custom_load(&d, file, (size_t)n, err, sizeof(err));
    assert(d.pool_len == pool);
    /* delete: a replaced built-in comes back, a new profile goes away with its rules */
    int gn = kbm_profile_export(&c, kbm_config_profile(&c, "gta5"), buf, sizeof(buf));
    char *pos = strstr(buf, "\"sens\": ") + 8;                   /* sens -> 30 */
    char *comma = strchr(pos, ',');
    memmove(pos + 2, comma, strlen(comma) + 1);
    pos[0] = '3'; pos[1] = '0';
    gn = (int)strlen(buf);
    int gi = kbm_custom_load(&d, buf, (size_t)gn, err, sizeof(err));
    assert(gi >= 0 && d.p[gi].custom && d.p[gi].sens == 30 && !kbm_profile_modified(&d.p[gi]));
    assert(!strcmp(p->name, "Mi juego \xc3\xa1"));                /* compaction kept other strings */
    assert(kbm_custom_delete(&d, "gta5") == 0 && !d.p[gi].custom && d.p[gi].sens == c.p[gi].sens);
    assert(kbm_custom_delete(&d, "gta5") == -1 && kbm_custom_delete(&d, "generic") == -1);
    snprintf(d.default_profile, sizeof(d.default_profile), "my_game");
    assert(kbm_custom_delete(&d, "my_game") == 0 && !kbm_config_profile(&d, "my_game"));
    assert(d.n_profiles == c.n_profiles && !kbm_config_title_target(&d, "PPSA11111") && !strcmp(d.default_profile, "generic"));
    kbm_config_resolve(&d, "PPSA99999", &r);
    assert(!strcmp(r.source, "rule") && !strcmp(r.p->id, "generic"));
}

/* Corsair-style pair: the keyboard (owner 0) also has a mouse interface, the
 * mouse (owner 1) also has a keyboard interface. Whichever is used drives. */
static void test_two_devices(void) {
    static KbmConfig c; kbm_config_defaults(&c);
    KbmEngine e; kbm_init(&e); load_profile(&e, &c, "re2r");
    uint8_t none[8] = {0}, w[8] = {0, 0, 0x1a, 0, 0, 0, 0, 0}, side[8] = {0, 0, 0x2c, 0, 0, 0, 0, 0};
    uint8_t m_idle[4] = {0}, m_move[4] = {0, 5, 0, 0}, m_click[4] = {1, 0, 0, 0}, m_up[4] = {0};
    /* the keyboard device's idle mouse interface reports first: it doesn't keep the real mouse out */
    assert(kbm_mouse(&e, 0, m_idle, 4, 1000) == 1 && e.mouse_owner == 0);
    assert(kbm_mouse(&e, 1, m_move, 4, 2000) == 1 && e.mouse_owner == 1);      /* real mouse takes over */
    assert(kbm_mouse(&e, 0, m_idle, 4, 3000) == 0 && e.mouse_owner == 1);      /* idle chatter ignored */
    /* the mouse device's keyboard interface: idle reports don't steal the keyboard */
    assert(kbm_keyboard(&e, 0, w, 8) == 1 && e.keyboard_owner == 0 && e.down[0x1a]);
    assert(kbm_keyboard(&e, 1, none, 8) == 0 && e.keyboard_owner == 0);
    assert(kbm_keyboard(&e, 1, side, 8) == 0 && e.down[0x1a] && !e.down[0x2c]);  /* W still held: no takeover */
    assert(kbm_keyboard(&e, 0, none, 8) == 1 && !e.down[0x1a]);
    assert(kbm_keyboard(&e, 1, side, 8) == 1 && e.keyboard_owner == 1 && e.down[0x2c]);   /* side button = Space */
    assert(kbm_keyboard(&e, 1, none, 8) == 1 && !e.down[0x2c]);
    assert(kbm_keyboard(&e, 0, w, 8) == 1 && e.keyboard_owner == 0);           /* and back */
    /* a held mouse button keeps the mouse on its device */
    assert(kbm_mouse(&e, 1, m_click, 4, 4000) == 1 && e.down[KBM_KEY_MOUSE1]);
    assert(kbm_mouse(&e, 0, m_move, 4, 5000) == 0 && e.mouse_owner == 1);
    assert(kbm_mouse(&e, 1, m_up, 4, 6000) == 1 && !e.down[KBM_KEY_MOUSE1]);
    assert(kbm_mouse(&e, 0, m_move, 4, 7000) == 1 && e.mouse_owner == 0);
}

static void test_xbox_pad(void) {
    /* Xbox One S style: interface 0 = GIP (FF/47/D0) with OUT 0x02 + IN 0x82 */
    const uint8_t one[] = {9,2,64,0,1,1,0,0xa0,0xfa,
        9,4,0,0,2,0xff,0x47,0xd0,0,
        7,5,0x02,3,64,0,4,
        7,5,0x82,3,64,0,4};
    KbmPadLayout L;
    assert(kbm_pad_find(one, sizeof(one), &L) && L.type == KBM_PAD_GIP && L.iface == 0 && L.ep_in == 0x82 && L.ep_out == 0x02);
    assert(!strcmp(kbm_pad_name(L.type), "Xbox One/Series"));
    /* Xbox 360 wired: XInput interface first, then the headset/security ones (ignored) */
    const uint8_t x360[] = {9,2,153,0,4,1,0,0xa0,0xfa,
        9,4,0,0,2,0xff,0x5d,0x01,0,
        17,0x21,0x00,0x01,0x01,0x25,0x81,0x14,0,0,0,0,0x13,0x01,0x08,0,0,
        7,5,0x81,3,32,0,4,
        7,5,0x01,3,32,0,8,
        9,4,1,0,4,0xff,0x5d,0x03,0,
        7,5,0x82,3,32,0,2};
    assert(kbm_pad_find(x360, sizeof(x360), &L) && L.type == KBM_PAD_X360 && L.iface == 0 && L.ep_in == 0x81 && L.ep_out == 0x01);
    /* a boot keyboard is not a pad, and garbage doesn't crash */
    const uint8_t kb[] = {9,2,34,0,1,1,0,0xa0,0x32, 9,4,0,0,1,3,1,1,0, 7,5,0x81,3,8,0,10};
    assert(!kbm_pad_find(kb, sizeof(kb), &L) && L.type == KBM_PAD_NONE && L.ep_in == -1);
    const uint8_t bad[] = {9,4,0,0,2,0xff,0x47,0xd0,0, 200,5};
    assert(!kbm_pad_find(bad, sizeof(bad), &L));
    /* 360 report: A + LB + Start + dpad up, LT full, left stick right/up, right stick centered */
    uint8_t r[20] = {0x00, 0x14, 0x01 | 0x10, 0x01 | 0x10, 255, 0,
                     0xff, 0x7f,  0xff, 0x7f,  0x10, 0x00,  0xf0, 0xff};
    KbmPadState st; memset(&st, 0, sizeof(st));
    assert(kbm_pad_parse_x360(r, sizeof(r), &st) && st.connected);
    assert(st.buttons == (KBM_BTN_CROSS | KBM_BTN_L1 | KBM_BTN_OPTIONS | KBM_BTN_UP | KBM_BTN_L2));
    assert(st.l2 == 255 && st.r2 == 0 && st.lx == 255 && st.ly == 1 && st.rx == 128 && st.ry == 128);
    r[1] = 0x03; assert(!kbm_pad_parse_x360(r, 3, &st));          /* LED status message: ignored */
    /* merge: buttons combined, a moving pad stick wins, triggers max, idle pad stick keeps the mouse */
    KbmFrame f = { KBM_BTN_SQUARE, 128, 128, 200, 60, 0, 40 };
    KbmPadState p = { 1, KBM_BTN_CROSS, 128, 10, 130, 126, 90, 0 };
    kbm_pad_merge(&f, &p);
    assert(f.buttons == (KBM_BTN_SQUARE | KBM_BTN_CROSS) && f.lx == 128 && f.ly == 10 && f.rx == 200 && f.ry == 60 && f.l2 == 90 && f.r2 == 40);
    p.connected = 0; p.buttons = KBM_BTN_PS; kbm_pad_merge(&f, &p);
    assert(!(f.buttons & KBM_BTN_PS));
}

static void test_logitech_wheel(void) {
    KbmWheelId id;
    assert(kbm_wheel_identify(0x046d, 0xc260, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_PS && !id.g923);
    assert(kbm_wheel_identify(0x046d, 0xc24f, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_NATIVE && !strcmp(kbm_wheel_name(&id), "Logitech G29"));
    assert(kbm_wheel_identify(0x046d, 0xc267, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_G923_PS && id.g923);
    assert(kbm_wheel_identify(0x046d, 0xc294, 0x1352, NULL, 0, &id) && id.mode == KBM_WHEEL_COMPAT && !id.g923);   /* G29 */
    assert(kbm_wheel_identify(0x046d, 0xc294, 0x3801, NULL, 0, &id) && id.mode == KBM_WHEEL_COMPAT && id.g923);    /* G923 */
    assert(!kbm_wheel_identify(0x046d, 0xc294, 0x0100, NULL, 0, &id));         /* a real old Driving Force */
    assert(!kbm_wheel_identify(0x046d, 0xc52b, 0, NULL, 0, &id));              /* Logitech receiver */
    assert(!kbm_wheel_identify(0x054c, 0xc260, 0, NULL, 0, &id));
    /* configuration: one HID interface, IN 0x81 + OUT 0x01 */
    const uint8_t cfg[] = {9,2,41,0,1,1,0,0x80,0x32, 9,4,0,0,2,3,0,0,0, 9,0x21,0x11,0x01,0,1,0x22,0xa0,0,
                           7,5,0x81,3,64,0,1, 7,5,0x01,3,64,0,1};
    KbmPadLayout L;
    assert(kbm_wheel_find_iface(cfg, sizeof(cfg), &L) && L.type == KBM_PAD_WHEEL && L.iface == 0 && L.ep_in == 0x81 && L.ep_out == 0x01);
    const uint8_t vendor[] = {9,2,25,0,1,1,0,0x80,0x32, 9,4,0,0,1,0xff,0,0,0, 7,5,0x81,3,64,0,1};
    assert(!kbm_wheel_find_iface(vendor, sizeof(vendor), &L));

    /* native 12-byte: cross + right paddle + options, hat right, wheel 1/4 right, gas floored, 3rd gear */
    uint8_t nr[12] = {0x10 | 2, 0x01 | 0x20, 4, 0x10, 0x00, 0xa0, 0, 255, 255, 0, 0, 0};
    uint8_t rest[12] = {8, 0, 0, 0, 0x00, 0x80, 255, 255, 255, 0, 0, 0};
    assert(kbm_wheel_guess_inverted(KBM_WHEEL_NATIVE, rest, 12) == 1);
    KbmWheelRaw w;
    assert(kbm_wheel_parse(KBM_WHEEL_NATIVE, nr, 12, 1, &w));
    assert(w.buttons == (KBM_BTN_CROSS | KBM_BTN_RIGHT | KBM_BTN_R1 | KBM_BTN_OPTIONS | KBM_BTN_PS));
    assert(w.steer == 0xa000 && w.gas == 65535 && w.brake == 0 && w.gear == 3);
    assert(!kbm_wheel_parse(KBM_WHEEL_NATIVE, nr, 8, 1, &w));
    /* PS mode 64-byte (GIMX layout): square + L1 paddle + PS, wheel full left, brake half, reverse gear */
    uint8_t pr[64]; memset(pr, 0, sizeof(pr));
    pr[0] = 0x01; pr[5] = 0x08 | 0x10; pr[6] = 0x01; pr[7] = 0x01;
    pr[43] = 0; pr[44] = 0; pr[45] = 0xff; pr[46] = 0xff; pr[47] = 0xff; pr[48] = 0x7f; pr[49] = 0xff; pr[50] = 0xff; pr[51] = 0x80;
    assert(kbm_wheel_guess_inverted(KBM_WHEEL_PS, pr, 64) == 1);
    assert(kbm_wheel_parse(KBM_WHEEL_PS, pr, 64, 1, &w));
    assert(w.buttons == (KBM_BTN_SQUARE | KBM_BTN_L1 | KBM_BTN_PS) && w.steer == 0 && w.gas == 0 && w.brake > 32000 && w.brake < 33000 && w.gear == 7);
    pr[0] = 0x02; assert(!kbm_wheel_parse(KBM_WHEEL_PS, pr, 64, 1, &w));

    /* shaping: car 720 on a 720 hardware range, 25% anti-deadzone */
    KbmWheelCfg c = { 720, 180, 360, 25, 10, 1 };
    KbmWheelRaw r; memset(&r, 0, sizeof(r)); r.steer = 32768;
    KbmPadState s;
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s);
    assert(s.connected && s.lx == 128 && s.ly == 128 && s.l2 == 0 && s.r2 == 0);
    r.steer = 65535;                         /* full lock right */
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s); assert(s.lx == 255);
    r.steer = 32768 + 600;                   /* ~6.6 degrees: just past centre, jumps to the anti-deadzone */
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s); assert(s.lx >= 128 + 32 && s.lx <= 128 + 36);
    r.steer = 32768 - 16384;                 /* 180 degrees left of 720: half way */
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s); assert(s.lx < 128 - 70 && s.lx > 128 - 85);
    kbm_wheel_shape(&r, &c, KBM_LAYER_BIKE, 720, 1, &s);   assert(s.lx == 1);           /* bike lock 180: full */
    kbm_wheel_shape(&r, &c, KBM_LAYER_BIKE, 180, 1, &s);   assert(s.lx < 128 - 70);     /* wheel set to 180 */
    r.steer = 32768; r.gas = 65535; r.brake = 32768;
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s); assert(s.r2 == 255 && s.l2 >= 135 && s.l2 <= 142);
    r.gear = 7;                              /* shifter in R: gas pedal reverses (L2) */
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 720, 1, &s); assert(s.l2 == 255 && s.r2 >= 135 && s.r2 <= 142);
    r.buttons = KBM_BTN_CROSS; r.steer = 0;
    kbm_wheel_shape(&r, &c, KBM_LAYER_FOOT, 720, 0, &s);   /* GTA on foot: buttons only */
    assert(s.buttons == KBM_BTN_CROSS && s.lx == 128 && s.l2 == 0 && s.r2 == 0);
    assert(kbm_wheel_degrees(&c, KBM_LAYER_AIR) == 360 && kbm_wheel_degrees(&c, KBM_LAYER_FOOT) == 720);

    /* Thrustmaster: T300 RS in PS4 position / T-GT II PC = PS4-style report, 0x60 commands; other b6xx are recorded */
    assert(kbm_wheel_identify(0x044f, 0xb66d, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_PS && id.ffb == KBM_FFB_TM && id.max_deg == 1080);
    assert(!strcmp(kbm_wheel_name(&id), "Thrustmaster T300/T-GT II"));
    assert(kbm_wheel_identify(0x044f, 0xb681, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_CAPTURE && !strcmp(kbm_wheel_name(&id), "Thrustmaster T-GT II (GT)"));
    assert(kbm_wheel_identify(0x044f, 0xb65d, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_CAPTURE);
    assert(!kbm_wheel_identify(0x044f, 0xb10a, 0, NULL, 0, &id));        /* a Thrustmaster joystick */
    /* Hori Apex: PC position = Xbox 360 reports; known id or a wheel-ish name on an Xbox 360 interface */
    assert(kbm_wheel_identify(0x0f0d, 0x00a4, 0, NULL, 0, &id) && id.mode == KBM_WHEEL_XINPUT && id.ffb == KBM_FFB_NONE && id.max_deg == 270);
    assert(kbm_wheel_identify(0x0f0d, 0x0199, 0, "HORI Racing Wheel APEX", 1, &id) && id.mode == KBM_WHEEL_XINPUT);
    assert(kbm_wheel_identify(0x0f0d, 0x0199, 0, "Racing Wheel Apex", 0, &id) && id.mode == KBM_WHEEL_CAPTURE);
    assert(!kbm_wheel_identify(0x0f0d, 0x0092, 0, "HORI Fighting Commander", 1, &id));
    assert(kbm_wheel_identify(0x046d, 0xc260, 0, NULL, 0, &id) && id.ffb == KBM_FFB_LOGI && id.brand == KBM_WBRAND_LOGI);
    /* Xbox 360 report: wheel half right, gas floored, A + guide */
    uint8_t xr[20] = {0x00, 0x14, 0x00, 0x14, 0x00, 0xff, 0x00, 0x40, 0, 0, 0, 0, 0, 0};
    assert(kbm_wheel_guess_inverted(KBM_WHEEL_XINPUT, xr, 20) == 0);
    assert(kbm_wheel_parse(KBM_WHEEL_XINPUT, xr, 20, 0, &w));
    assert(w.buttons == (KBM_BTN_CROSS | KBM_BTN_PS) && w.gas == 65535 && w.brake == 0 && w.steer == 0xc000);
    /* a 270-degree wheel: the 720 car rotation is capped, full lock = full stick */
    memset(&r, 0, sizeof(r)); r.steer = 65535;
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 270, 1, &s); assert(s.lx == 255);
    r.steer = 32768 + 8192;                  /* 33.75 degrees of 270: a quarter */
    kbm_wheel_shape(&r, &c, KBM_LAYER_VEHICLE, 270, 1, &s); assert(s.lx > 128 + 50 && s.lx < 128 + 62);
    uint8_t tm[KBM_TM_CMD_LEN], tm2[2][KBM_TM_CMD_LEN];
    kbm_wheel_tm_open(tm, 1); assert(tm[0] == 0x60 && tm[1] == 0x01 && tm[2] == 0x05 && tm[3] == 0);
    kbm_wheel_tm_range(tm, 900); assert(tm[1] == 0x08 && tm[2] == 0x11 && (tm[3] | tm[4] << 8) == 900 * 0x3c);
    kbm_wheel_tm_range(tm, 5000); assert((tm[3] | tm[4] << 8) == 1080 * 0x3c);
    kbm_wheel_tm_spring(tm2, 100); assert(tm2[0][2] == 0x04 && tm2[0][3] == 0x01 && tm2[1][2] == 0x03 && tm2[1][3] == 0xff && tm2[1][4] == 0xff);
    kbm_wheel_tm_gain(tm, 100); assert(tm[1] == 0x02 && tm[2] == 0xff);
    /* a real T300 RS (044f:b66d, PS4 position) report, from a tester's log (v0.19, FW 10.60): at rest,
     * wheel 0x7fa7 at byte 43, the three pedals 0xffff (inverted). Then 45 degrees right of a 720 range
     * with gas half way, and 90 degrees left with the brake floored. */
    {
        static const char hex[] =
            "01808080800800000000000000000000000000000000000000000000000000000000000000000000000000a77fffffffffffff00ffff00000000000000000000";
        uint8_t t3[64];
        for (int i = 0; i < 64; ++i) { unsigned v; sscanf(hex + 2 * i, "%2x", &v); t3[i] = (uint8_t)v; }
        assert(kbm_wheel_guess_inverted(KBM_WHEEL_PS, t3, 64) == 1);
        assert(kbm_wheel_parse(KBM_WHEEL_PS, t3, 64, 1, &w));
        assert(w.steer == 0x7fa7 && w.gas == 0 && w.brake == 0 && w.clutch == 0 && w.buttons == 0 && w.gear == 0);
        kbm_wheel_shape(&w, &c, KBM_LAYER_VEHICLE, 720, 1, &s);
        assert(s.lx == 128 && s.l2 == 0 && s.r2 == 0);              /* 0.2 degrees off centre: rests */
        uint16_t st = 32768 + 45 * 65536 / 720;
        t3[43] = st & 0xff; t3[44] = st >> 8; t3[45] = 0xff; t3[46] = 0x7f;   /* gas half way (inverted 0x7fff) */
        assert(kbm_wheel_parse(KBM_WHEEL_PS, t3, 64, 1, &w));
        kbm_wheel_shape(&w, &c, KBM_LAYER_VEHICLE, 720, 1, &s);
        assert(s.lx > 128 + 32 && s.lx < 128 + 60 && s.r2 > 100 && s.r2 < 160 && s.l2 == 0);
        KbmFrame mf; memset(&mf, 0, sizeof(mf)); mf.lx = mf.ly = mf.rx = mf.ry = 128;
        kbm_pad_merge(&mf, &s);                                      /* what the virtual DualSense gets */
        assert(mf.lx == s.lx && mf.r2 == s.r2);
        st = 32768 - 90 * 65536 / 720;
        t3[43] = st & 0xff; t3[44] = st >> 8; t3[45] = t3[46] = 0xff; t3[47] = t3[48] = 0x00;
        assert(kbm_wheel_parse(KBM_WHEEL_PS, t3, 64, 1, &w));
        kbm_wheel_shape(&w, &c, KBM_LAYER_VEHICLE, 720, 1, &s);
        assert(s.lx > 128 - 70 && s.lx < 128 - 40 && s.l2 == 255 && s.r2 == 0);   /* a quarter of the lock + 25% anti-deadzone */
        t3[0] = 0x05;                                                /* another report id: not a wheel state */
        assert(!kbm_wheel_parse(KBM_WHEEL_PS, t3, 64, 1, &w));
        assert(!kbm_wheel_parse(KBM_WHEEL_PS, t3, 40, 1, &w));
    }
    /* the IN endpoint's polling interval and packet size are kept (logged when a wheel connects) */
    assert(kbm_wheel_find_iface(cfg, sizeof(cfg), &L) && L.in_interval == 1 && L.in_maxpkt == 64);

    /* commands (lg4ff) */
    uint8_t cmd[7], two[2][7]; int rid;
    kbm_wheel_cmd_range(cmd, 900); assert(cmd[0] == 0xf8 && cmd[1] == 0x81 && cmd[2] == 0x84 && cmd[3] == 0x03);
    kbm_wheel_cmd_range(cmd, 10);  assert(cmd[2] == 40 && cmd[3] == 0);
    assert(kbm_wheel_cmd_spring(two, 0) == 1 && two[0][0] == 0xf5);
    assert(kbm_wheel_cmd_spring(two, 100) == 2 && two[0][0] == 0xfe && two[0][1] == 0x0d && two[1][0] == 0x14);
    assert(two[0][2] == two[0][3] && two[0][2] == 0x07 && two[0][4] == 0xff);    /* lg4ff at 0xffff: a = (0xc*0xaaaa+6*0x5555)>>1 */
    kbm_wheel_cmd_spring(two, 40); assert(two[0][2] == 0x03 && two[0][4] == 0x4c);
    kbm_wheel_identify(0x046d, 0xc294, 0x1352, NULL, 0, &id);
    assert(kbm_wheel_cmd_native_switch(&id, two, &rid) == 2 && rid == 0 && two[0][1] == 0x0a && two[1][1] == 0x09 && two[1][2] == 0x05);
    kbm_wheel_identify(0x046d, 0xc267, 0, NULL, 0, &id);
    assert(kbm_wheel_cmd_native_switch(&id, two, &rid) == 1 && rid == 0x30 && two[0][2] == 0x07);
    kbm_wheel_identify(0x046d, 0xc260, 0, NULL, 0, &id);
    assert(kbm_wheel_cmd_native_switch(&id, two, &rid) == 0);
}


/* v0.21: PS5 KBM Bridge's /data/ps5-kbm is copied once to /data/ps5-control-hub */
static void put_text(const char *path, const char *text) { FILE *f = fopen(path, "w"); assert(f); fputs(text, f); fclose(f); }
static int get_text(const char *path, char *buf, size_t n) {
    FILE *f = fopen(path, "r"); if (!f) return 0;
    size_t r = fread(buf, 1, n - 1, f); buf[r] = 0; fclose(f); return 1;
}
/* issues #4 / #5: receivers that claim boot protocol but send their own reports */
static void test_hid_fixes(void) {
    KbmMouseFmt f; uint8_t o[4]; int sw;
    /* Razer HyperSpeed 1532:00b9: bytes from the issue */
    kbm_mouse_fmt_init(&f, 0x1532, 0x00b9);
    assert(f.mode == KBM_MFMT_HID16 && f.known);
    const uint8_t a[8] = {0, 0, 0, 0, 0x01, 0, 0, 0}, b[8] = {0, 0, 0, 0, 0xff, 0xff, 0x01, 0},
                  c[8] = {0x01, 0, 0, 0, 0, 0, 0, 0}, d[8] = {0, 0, 0, 0xff, 0, 0, 0, 0};
    assert(kbm_mouse_fix(&f, a, 8, o, &sw) && o[1] == 1 && o[2] == 0 && !sw);
    assert(kbm_mouse_fix(&f, b, 8, o, &sw) && (int8_t)o[1] == -1 && o[2] == 1);
    assert(kbm_mouse_fix(&f, c, 8, o, &sw) && o[0] == 1 && !o[1] && !o[2]);
    assert(kbm_mouse_fix(&f, d, 8, o, &sw) && (int8_t)o[3] == -1);
    /* fast flick: clamped to int8, the rest arrives with the next reports */
    const uint8_t big[8] = {0, 0, 0, 0, 0x2c, 0x01, 0x00, 0xff};   /* X=+300, Y=-256 */
    const uint8_t still[8] = {0};
    int sx = 0, sy = 0;
    assert(kbm_mouse_fix(&f, big, 8, o, &sw)); sx += (int8_t)o[1]; sy += (int8_t)o[2];
    for (int i = 0; i < 3; ++i) { assert(kbm_mouse_fix(&f, still, 8, o, &sw)); sx += (int8_t)o[1]; sy += (int8_t)o[2]; }
    assert(sx == 300 && sy == -256);
    /* ordinary boot mouse: never converted */
    kbm_mouse_fmt_init(&f, 0x046d, 0xc52b);
    const uint8_t m4[4] = {0, 5, 0xfb, 0};
    for (int i = 0; i < 100; ++i) assert(!kbm_mouse_fix(&f, m4, 4, o, &sw));
    assert(f.mode == KBM_MFMT_BOOT);
    /* unknown mouse with the 16-bit layout: switches after a run, back on boot movement */
    kbm_mouse_fmt_init(&f, 0x1234, 0x5678);
    int switched = 0;
    for (int i = 0; i < 40; ++i) {
        uint8_t r[8] = {0, 0, 0, 0, (uint8_t)(i & 1 ? 2 : 0xfe), (uint8_t)(i & 1 ? 0 : 0xff), 1, 0};
        int conv = kbm_mouse_fix(&f, r, 8, o, &sw);
        if (sw == KBM_MFMT_HID16) switched = i + 1;
        if (switched && i >= switched) assert(conv && o[2] == 1);
    }
    assert(switched > 0 && f.mode == KBM_MFMT_HID16);
    const uint8_t boot8[8] = {0, 3, 0, 0, 0, 0, 0, 0};
    assert(!kbm_mouse_fix(&f, boot8, 8, o, &sw) && sw == KBM_MFMT_BOOT);
    /* a still 8-byte boot mouse with constant vendor bytes is not mistaken for 16-bit */
    kbm_mouse_fmt_init(&f, 0x1234, 0x5679);
    const uint8_t junk[8] = {0, 0, 0, 0, 0x11, 0x22, 0x33, 0x44};
    for (int i = 0; i < 100; ++i) assert(!kbm_mouse_fix(&f, junk, 8, o, &sw));
    /* issue #9 Redragon K1NG M724 04d9:fc7a: [btn, 0, X lo, X hi, Y lo, Y hi, wheel, 0] */
    kbm_mouse_fmt_init(&f, 0x04d9, 0xfc7a);
    assert(f.mode == KBM_MFMT_HID16B && !f.known);
    const uint8_t rl[8] = {0, 0, 0xff, 0xff, 0, 0, 0, 0};              /* from the issue log: left 1 */
    assert(kbm_mouse_fix(&f, rl, 8, o, &sw) && (int8_t)o[1] == -1 && o[2] == 0 && o[3] == 0 && !sw);
    const uint8_t rd[8] = {0x04, 0, 0, 0, 0x05, 0, 0xff, 0};           /* middle button, down 5, wheel -1 */
    assert(kbm_mouse_fix(&f, rd, 8, o, &sw) && o[0] == 4 && o[1] == 0 && o[2] == 5 && (int8_t)o[3] == -1);
    const uint8_t rf[8] = {0, 0, 0x2c, 0x01, 0, 0, 0, 0};              /* +300: carried */
    sx = 0;
    assert(kbm_mouse_fix(&f, rf, 8, o, &sw)); sx += (int8_t)o[1];
    for (int i = 0; i < 3; ++i) { assert(kbm_mouse_fix(&f, still, 8, o, &sw)); sx += (int8_t)o[1]; }
    assert(sx == 300);
    /* same layout, unknown id: X-only, Y-only and diagonal moves never flip between layouts */
    kbm_mouse_fmt_init(&f, 0x04d9, 0x1111);
    int flips = 0, last = f.mode;
    for (int i = 0; i < 300; ++i) {
        int ph = (i / 20) % 3, dx = ph != 1 ? (i & 1 ? 3 : -4) : 0, dy = ph != 0 ? (i & 2 ? 2 : -6) : 0;
        uint8_t r[8] = {0, 0, (uint8_t)dx, (uint8_t)(dx < 0 ? 0xff : 0), (uint8_t)dy, (uint8_t)(dy < 0 ? 0xff : 0), 0, 0};
        int conv = kbm_mouse_fix(&f, r, 8, o, &sw);
        if (f.mode != last) { ++flips; last = f.mode; }
        if (f.mode == KBM_MFMT_HID16B) assert(conv && (int8_t)o[1] == dx && (int8_t)o[2] == dy);
    }
    assert(f.mode == KBM_MFMT_HID16B && flips <= 2);
    /* a real boot mouse moving only up and down is not mistaken for it */
    kbm_mouse_fmt_init(&f, 0x04d9, 0x2222);
    for (int i = 0; i < 200; ++i) {
        uint8_t r[8] = {0, 0, (uint8_t)(i & 1 ? 4 : -4), 0, 0, 0, 0, 0};
        assert(!kbm_mouse_fix(&f, r, 8, o, &sw));
    }
    assert(f.mode == KBM_MFMT_BOOT);
    /* preset layout, but byte 1 moves: it was a boot mouse */
    kbm_mouse_fmt_init(&f, 0x04d9, 0xfc7a);
    const uint8_t bt[8] = {0, 7, 2, 0, 0, 0, 0, 0};
    assert(!kbm_mouse_fix(&f, bt, 8, o, &sw) && sw == KBM_MFMT_BOOT && f.mode == KBM_MFMT_BOOT);
    /* keyboards */
    assert(!kbm_keyboard_ignore(8, 0) && !kbm_keyboard_ignore(8, 1));
    assert(kbm_keyboard_ignore(16, 1));        /* macro-key interface of a mouse receiver */
    assert(!kbm_keyboard_ignore(16, 0));       /* plain keyboard: read the first 8 bytes as before */
    assert(kbm_keyboard_ignore(4, 0));
}

/* v0.22: real DualSense ids from the kernel log, each turned off at most once */
static void test_ds_off(void) {
    KbmDevEvent e; KbmDsTracker t; memset(&t, 0, sizeof(t));
    /* Ghostcontrol's own virtual device line: never a candidate */
    assert(kbm_dev_parse_klog("[MBus] DEVICE_ADDED type:1 subType:22 capabilityBattery:0 DeviceId:0x30000000a", &e));
    assert(e.event == KBM_DEV_ADDED && e.id == 0x30000000aull && e.subtype == 22 && e.battery == 0);
    assert(!kbm_ds_track(&t, &e) && !kbm_ds_pick(&t));
    /* a wheel / keyboard: no battery */
    assert(kbm_dev_parse_klog("DEVICE_ADDED subType:5 capabilityBattery:0 deviceId=0x2000000b1", &e) && !kbm_ds_track(&t, &e));
    /* the real DualSense */
    assert(kbm_dev_parse_klog("mbus: DEVICE_ADDED subType:1 capabilityBattery:1 DeviceId:0x10000002f other", &e));
    assert(kbm_ds_track(&t, &e) && t.n_on == 1 && kbm_ds_pick(&t) == 0x10000002full);
    assert(!kbm_ds_track(&t, &e));                          /* same line twice */
    kbm_ds_mark_done(&t, 0x10000002full);
    assert(!kbm_ds_pick(&t) && kbm_ds_is_done(&t, 0x10000002full));
    /* the user turns it off and on again: left alone */
    assert(kbm_dev_parse_klog("DEVICE_REMOVED DeviceId:0x10000002f", &e) && e.event == KBM_DEV_REMOVED);
    assert(kbm_ds_track(&t, &e) && t.n_on == 0);
    assert(kbm_dev_parse_klog("DEVICE_ADDED subType:1 capabilityBattery:1 DeviceId:0x10000002f", &e) && kbm_ds_track(&t, &e));
    assert(!kbm_ds_pick(&t));
    /* a second controller is still picked */
    assert(kbm_dev_parse_klog("DEVICE_ADDED subType:1 capabilityBattery:1 DeviceId:0x100000030", &e) && kbm_ds_track(&t, &e));
    assert(kbm_ds_pick(&t) == 0x100000030ull);
    /* lines that aren't device events */
    assert(!kbm_dev_parse_klog("DEVICE_ADDED without an id", &e));
    assert(!kbm_dev_parse_klog("something DeviceId:0x10", &e));
    assert(!kbm_dev_parse_klog(NULL, &e));
    /* v0.24 automatic switch */
    assert(kbm_dev_parse_klog("DEVICE_ADDED subType:1 capabilityBattery:1 DeviceId:0x10000002f", &e) && kbm_dev_is_real_added(&e));
    assert(kbm_dev_parse_klog("DEVICE_ADDED subType:22 capabilityBattery:0 DeviceId:0x30000000a", &e) && !kbm_dev_is_real_added(&e));
    assert(kbm_dev_parse_klog("DEVICE_REMOVED DeviceId:0x10000002f", &e) && !kbm_dev_is_real_added(&e));
    kbm_ds_forget_done(&t);
    assert(kbm_ds_pick(&t) == 0x10000002full);                      /* may be turned off again */
    assert(kbm_pad_at_rest(0, 10, 0) && !kbm_pad_deliberate(0, 10, 0));
    assert(!kbm_pad_deliberate(0, 100, 0) && kbm_pad_deliberate(0, 0, 200) && kbm_pad_deliberate(0x4000, 0, 0));
    assert(!kbm_pad_at_rest(0, 0, 90));
    /* v0.25 switch combo: Create + Options held 1 s, once per hold */
    KbmCombo cb; memset(&cb, 0, sizeof(cb));
    const uint32_t both = KBM_BTN_CREATE | KBM_BTN_OPTIONS;
    assert(!kbm_combo_step(&cb, KBM_BTN_OPTIONS, 1000) && !kbm_combo_held(KBM_BTN_OPTIONS));
    assert(!kbm_combo_step(&cb, both, 2000) && kbm_combo_held(both | KBM_BTN_CROSS));
    assert(!kbm_combo_step(&cb, both, 2000 + 900000000ull));
    assert(kbm_combo_step(&cb, both, 2000 + 1000000000ull));
    assert(!kbm_combo_step(&cb, both, 2000 + 3000000000ull));        /* still held: no repeat */
    assert(!kbm_combo_step(&cb, 0, 5000000000ull));
    assert(!kbm_combo_step(&cb, both, 6000000000ull) && kbm_combo_step(&cb, both, 7000000000ull));
    assert(!kbm_combo_step(&cb, KBM_BTN_CREATE, 7100000000ull) && !kbm_combo_step(&cb, both, 7200000000ull));   /* let go of one: starts over */
}

/* issue #8: WebSocket pieces of the keyboard/mouse-from-a-PC server */
static void test_netin(void) {
    uint8_t d[20];
    kbm_sha1((const uint8_t *)"abc", 3, d);
    assert(d[0] == 0xa9 && d[1] == 0x99 && d[19] == 0x9d);        /* a9993e36...9cd0d89d */
    char longmsg[] = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    kbm_sha1((const uint8_t *)longmsg, strlen(longmsg), d);
    assert(d[0] == 0x84 && d[1] == 0x98 && d[19] == 0xf1);        /* 84983e44...e54670f1 */
    char acc[32];
    kbm_ws_accept("dGhlIHNhbXBsZSBub25jZQ==", acc);                 /* RFC 6455 example */
    assert(!strcmp(acc, "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="));
    char key[64];
    assert(kbm_ws_find_key("GET / HTTP/1.1\r\nHost: x\r\nsec-websocket-key: abc==\r\n\r\n", key, sizeof(key)) && !strcmp(key, "abc=="));
    assert(!kbm_ws_find_key("GET / HTTP/1.1\r\n\r\n", key, sizeof(key)));
    /* masked binary frame "K" + 8 bytes */
    uint8_t msg[9] = {'K', 0x02, 0, 0x1a, 0, 0, 0, 0, 0}, mask[4] = {1, 2, 3, 4}, fr[64];
    fr[0] = 0x82; fr[1] = 0x80 | 9; memcpy(fr + 2, mask, 4);
    for (int i = 0; i < 9; ++i) fr[6 + i] = msg[i] ^ mask[i & 3];
    KbmWsFrame f;
    assert(kbm_ws_parse(fr, 5, 256, &f) == 0);                     /* incomplete */
    assert(kbm_ws_parse(fr, 15, 256, &f) == 1 && f.opcode == 2 && f.payload_len == 9 && f.header_len == 6);
    uint8_t out[8];
    assert(kbm_net_decode(fr + 6, 9, out) == KBM_NET_KEYS && out[0] == 0x02 && out[2] == 0x1a);
    uint8_t um[3] = {0x82, 0x01, 'P'};
    assert(kbm_ws_parse(um, 3, 256, &f) == -1);                    /* unmasked: rejected */
    const uint8_t m[7] = {'M', 0x01, 0x2c, 0x01, 0xff, 0xff, 0xff};  /* left button, dx 300, dy -1, wheel -1 */
    assert(kbm_net_decode(m, 7, out) == KBM_NET_MOUSE && out[0] == 1 && out[3] == 0xff && out[4] == 0x2c && out[5] == 1 && out[6] == 0xff && out[7] == 0xff);
    KbmMouseFmt mf; memset(&mf, 0, sizeof(mf)); mf.mode = KBM_MFMT_HID16; mf.known = 1;
    uint8_t b4[4]; int sw;
    assert(kbm_mouse_fix(&mf, out, 8, b4, &sw) && b4[1] == 127 && (int8_t)b4[2] == -1 && (int8_t)b4[3] == -1);
    assert(kbm_net_decode((const uint8_t *)"P", 1, out) == KBM_NET_PING);
    assert(kbm_net_decode((const uint8_t *)"K12", 3, out) == -1 && kbm_net_decode((const uint8_t *)"X", 1, out) == -1);
}

static void test_settings_move(void) {
    char root[] = "/tmp/kbm_migrate_XXXXXX";
    assert(mkdtemp(root));
    char od[300], nd[300], p[400], buf[64], msg[512];
    struct stat st;
    snprintf(od, sizeof od, "%s/ps5-kbm", root);
    snprintf(nd, sizeof nd, "%s/ps5-control-hub", root);
    assert(kbm_migrate_settings(od, nd, msg, sizeof msg) == 0 && !msg[0] && stat(nd, &st) != 0);   /* fresh install */
    assert(mkdir(od, 0755) == 0);
    snprintf(p, sizeof p, "%s/config.ini", od); put_text(p, "sens=7\n");
    snprintf(p, sizeof p, "%s/gta6_vehicles.txt", od); put_text(p, "0a38d858 car\n");
    snprintf(p, sizeof p, "%s/launch.ini", od); put_text(p, "standby=1\n");
    snprintf(p, sizeof p, "%s/profiles", od); assert(mkdir(p, 0755) == 0);
    snprintf(p, sizeof p, "%s/profiles/mine.json", od); put_text(p, "{\"id\":\"mine\"}");
    snprintf(p, sizeof p, "%s/profiles/other.json", od); put_text(p, "{}");
    assert(kbm_migrate_settings(od, nd, msg, sizeof msg) == 4);
    assert(strstr(msg, "4 file(s)") && !strstr(msg, "could not"));
    snprintf(p, sizeof p, "%s/config.ini", nd); assert(get_text(p, buf, sizeof buf) && !strcmp(buf, "sens=7\n"));
    snprintf(p, sizeof p, "%s/gta6_vehicles.txt", nd); assert(get_text(p, buf, sizeof buf) && !strcmp(buf, "0a38d858 car\n"));
    snprintf(p, sizeof p, "%s/profiles/mine.json", nd); assert(get_text(p, buf, sizeof buf) && !strcmp(buf, "{\"id\":\"mine\"}"));
    snprintf(p, sizeof p, "%s/launch.ini", nd); assert(stat(p, &st) != 0);        /* the one-shot hint stays behind */
    snprintf(p, sizeof p, "%s/config.ini", od); assert(stat(p, &st) == 0);         /* copied, not moved */
    put_text(p, "sens=1\n");                                                      /* once moved, never again */
    assert(kbm_migrate_settings(od, nd, msg, sizeof msg) == 0);
    snprintf(p, sizeof p, "%s/config.ini", nd); assert(get_text(p, buf, sizeof buf) && !strcmp(buf, "sens=7\n"));
    char cmd[400]; snprintf(cmd, sizeof cmd, "rm -rf '%s'", root); assert(system(cmd) == 0);
}

int main(void) {
    test_keys();
    test_re2r_defaults();
    test_requiem_wheel();
    test_rate_independent_mouse();
    test_ads_and_pointer();
    test_capture();
    test_config_roundtrip();
    test_launch_hint();
    test_title_db();
    test_vehicle_layers();
    test_ps_menu();
    test_stick_shaping();
    test_usb_descriptor_parser();
    test_custom_profiles();
    test_xbox_pad();
    test_two_devices();
    test_logitech_wheel();
    test_settings_move();
    test_hid_fixes();
    test_ds_off();
    test_netin();
    puts("PASS: keys, RE2R/Requiem defaults, combos, wheel, rate-independent mouse, capture, config INI/JSON, title DB + auto profile, vehicle layers, PS5 menu profile, stick shaping + dead-zone finder, HID parser, custom profiles import/export, Xbox pads, two keyboard/mouse devices, Logitech wheel, settings folder move, non-boot mouse/keyboard reports, DualSense off tracker, LAN keyboard/mouse protocol");
    return 0;
}
