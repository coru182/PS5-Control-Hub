/* SPDX-License-Identifier: GPL-3.0-or-later
 * Logitech G29 / G923 (PlayStation versions). See kbm_wheel.h for sources.
 */
#include "kbm_wheel.h"

#include <string.h>

static int has_word(const char *s, const char *w) {
    if (!s) return 0;
    size_t n = strlen(w);
    for (; *s; ++s) {
        size_t k = 0;
        while (k < n && s[k] && ((s[k] | 0x20) == (w[k] | 0x20))) ++k;
        if (k == n) return 1;
    }
    return 0;
}

int kbm_wheel_identify(uint16_t vid, uint16_t pid, uint16_t bcd, const char *product, int xinput, KbmWheelId *out) {
    KbmWheelId id;
    memset(&id, 0, sizeof(id));
    id.pid = pid;
    if (vid == KBM_TM_VID) {
        id.brand = KBM_WBRAND_TM;
        id.max_deg = 1080;
        if (pid == 0xb66d) { id.mode = KBM_WHEEL_PS; id.ffb = KBM_FFB_TM; }        /* T300 RS (PS4 position), T-GT II (PC) */
        else if (pid >= 0xb600 && pid <= 0xb6ff) id.mode = KBM_WHEEL_CAPTURE;     /* T-GT II GT mode (b681), T-GT, PS3/PC position (b65d/b66e)... */
        if (!id.mode) id.brand = 0;
    } else if (vid == KBM_HORI_VID) {
        int wheelish = has_word(product, "wheel") || has_word(product, "apex") || has_word(product, "racing");
        if (pid == 0x00a4 || (xinput && wheelish)) { id.mode = KBM_WHEEL_XINPUT; id.brand = KBM_WBRAND_HORI; id.max_deg = 270; }
        else if (wheelish) { id.mode = KBM_WHEEL_CAPTURE; id.brand = KBM_WBRAND_HORI; id.max_deg = 270; }
    } else if (vid == KBM_LOGI_VID) {
        id.brand = KBM_WBRAND_LOGI;
        id.max_deg = 900;
        switch (pid) {
        case 0xc260: id.mode = KBM_WHEEL_PS; break;
        case 0xc24f: id.mode = KBM_WHEEL_NATIVE; break;
        case 0xc266: id.mode = KBM_WHEEL_NATIVE; id.g923 = 1; break;
        case 0xc267: id.mode = KBM_WHEEL_G923_PS; id.g923 = 1; break;
        case 0xc294:   /* "Driving Force" compatibility mode: G29 or G923 tell themselves apart by bcdDevice (new-lg4ff) */
            if ((bcd & 0xff00) == 0x3800) { id.mode = KBM_WHEEL_COMPAT; id.g923 = 1; }
            else if ((bcd & 0xfff8) == 0x1350 || (bcd & 0xff00) == 0x8900) id.mode = KBM_WHEEL_COMPAT;
            break;   /* an actual old Driving Force: not ours */
        default: break;
        }
        if (id.mode == KBM_WHEEL_PS || id.mode == KBM_WHEEL_NATIVE) id.ffb = KBM_FFB_LOGI;
        if (!id.mode) id.brand = 0;
    }
    if (out) *out = id;
    return id.mode != KBM_WHEEL_NONE;
}

const char *kbm_wheel_name(const KbmWheelId *id) {
    if (!id) return "";
    if (id->brand == KBM_WBRAND_TM) {
        if (id->mode == KBM_WHEEL_PS) return "Thrustmaster T300/T-GT II";
        if (id->pid == 0xb681) return "Thrustmaster T-GT II (GT)";
        if (id->pid == 0xb65d) return "Thrustmaster (PS3/PC pos.)";
        return "Thrustmaster wheel";
    }
    if (id->brand == KBM_WBRAND_HORI) return id->mode == KBM_WHEEL_XINPUT ? "Hori Racing Wheel Apex" : "Hori wheel";
    switch (id->mode) {
    case KBM_WHEEL_PS: return "Logitech G29 (PS mode)";
    case KBM_WHEEL_NATIVE: return id->g923 ? "Logitech G923" : "Logitech G29";
    case KBM_WHEEL_COMPAT: return id->g923 ? "Logitech G923 (compat)" : "Logitech G29 (compat)";
    case KBM_WHEEL_G923_PS: return "Logitech G923 (PS mode)";
    default: return "";
    }
}

int kbm_wheel_find_iface(const uint8_t *d, size_t n, KbmPadLayout *out) {
    if (!out) return 0;
    out->type = KBM_PAD_NONE; out->iface = out->ep_in = out->ep_out = -1;
    out->in_interval = -1; out->in_maxpkt = 0;
    if (!d || n < 9) return 0;
    int in_hid = 0, iface = -1;
    for (size_t i = 0; i + 2 <= n;) {
        uint8_t len = d[i], type = d[i + 1];
        if (len < 2 || (size_t)len > n - i) return 0;
        if (type == 4 && len >= 9) {                       /* interface */
            if (out->ep_in >= 0) break;                    /* first HID interface only */
            in_hid = d[i + 3] == 0 && d[i + 5] == 3;
            iface = d[i + 2];
            out->ep_out = -1;
        } else if (type == 5 && len >= 7 && in_hid && (d[i + 3] & 3) == 3) {   /* interrupt endpoint */
            if ((d[i + 2] & 0x80) && out->ep_in < 0) {
                out->ep_in = d[i + 2]; out->iface = iface;
                out->in_maxpkt = d[i + 4] | (d[i + 5] & 0x07) << 8; out->in_interval = d[i + 6];
            }
            else if (!(d[i + 2] & 0x80) && out->ep_out < 0) out->ep_out = d[i + 2];
        }
        i += len;
    }
    if (out->ep_in < 0) { out->iface = out->ep_out = -1; return 0; }
    out->type = KBM_PAD_WHEEL;
    return 1;
}

static uint32_t hat_bits(int h) {
    static const uint32_t m[8] = {
        KBM_BTN_UP, KBM_BTN_UP | KBM_BTN_RIGHT, KBM_BTN_RIGHT, KBM_BTN_DOWN | KBM_BTN_RIGHT,
        KBM_BTN_DOWN, KBM_BTN_DOWN | KBM_BTN_LEFT, KBM_BTN_LEFT, KBM_BTN_UP | KBM_BTN_LEFT };
    return h >= 0 && h < 8 ? m[h] : 0;
}

static uint16_t pedal(uint32_t v16, int inverted) { return (uint16_t)(inverted ? 65535u - v16 : v16); }

int kbm_wheel_guess_inverted(int mode, const uint8_t *b, size_t n) {
    if (mode == KBM_WHEEL_XINPUT) return n >= 6 && b[4] > 0xc0 && b[5] > 0xc0;   /* triggers: 0 at rest */
    if (mode == KBM_WHEEL_PS) {
        if (n < 49 || b[0] != 0x01) return 1;
        unsigned g = b[45] | b[46] << 8, k = b[47] | b[48] << 8;
        return !(g < 0x4000 && k < 0x4000);
    }
    if (n < 8) return 1;
    return !(b[6] < 0x40 && b[7] < 0x40);   /* both pedals near 0 at rest = not inverted */
}

int kbm_wheel_parse(int mode, const uint8_t *b, size_t n, int inv, KbmWheelRaw *o) {
    if (!b || !o) return 0;
    KbmWheelRaw r;
    memset(&r, 0, sizeof(r));
    if (mode == KBM_WHEEL_PS) {
        /* GIMX s_report_g29Ps4: id 0x01, DS4-style buttons at 5..7, wheel data from byte 43 */
        if (n < 55 || b[0] != 0x01) return 0;
        uint8_t hb = b[5];
        unsigned bt = b[6] | b[7] << 8;
        r.buttons = hat_bits(hb & 0x0f);
        if (hb & 0x10) r.buttons |= KBM_BTN_SQUARE;
        if (hb & 0x20) r.buttons |= KBM_BTN_CROSS;
        if (hb & 0x40) r.buttons |= KBM_BTN_CIRCLE;
        if (hb & 0x80) r.buttons |= KBM_BTN_TRIANGLE;
        if (bt & 0x0001) r.buttons |= KBM_BTN_L1;      /* left paddle */
        if (bt & 0x0002) r.buttons |= KBM_BTN_R1;      /* right paddle */
        if (bt & 0x0004) r.buttons |= KBM_BTN_L2;
        if (bt & 0x0008) r.buttons |= KBM_BTN_R2;
        if (bt & 0x0010) r.buttons |= KBM_BTN_CREATE;
        if (bt & 0x0020) r.buttons |= KBM_BTN_OPTIONS;
        if (bt & 0x0040) r.buttons |= KBM_BTN_L3;
        if (bt & 0x0080) r.buttons |= KBM_BTN_R3;
        if (bt & 0x0100) r.buttons |= KBM_BTN_PS;
        r.steer = (uint16_t)(b[43] | b[44] << 8);
        r.gas = pedal(b[45] | b[46] << 8, inv);
        r.brake = pedal(b[47] | b[48] << 8, inv);
        r.clutch = pedal(b[49] | b[50] << 8, inv);
        uint8_t g = b[51];
        r.gear = g & 0x80 ? 7 : g & 0x20 ? 6 : g & 0x10 ? 5 : g & 0x08 ? 4 : g & 0x04 ? 3 : g & 0x02 ? 2 : g & 0x01 ? 1 : 0;
        r.dial = b[54] & 0x04 ? 1 : b[54] & 0x02 ? -1 : 0;
    } else if (mode == KBM_WHEEL_NATIVE) {
        /* 12-byte native report (lib-g29): steering 16-bit at 4..5, pedals 8-bit at 6..8 */
        if (n < 12) return 0;
        r.buttons = hat_bits(b[0] & 0x0f);
        if (b[0] & 0x10) r.buttons |= KBM_BTN_CROSS;
        if (b[0] & 0x20) r.buttons |= KBM_BTN_SQUARE;
        if (b[0] & 0x40) r.buttons |= KBM_BTN_CIRCLE;
        if (b[0] & 0x80) r.buttons |= KBM_BTN_TRIANGLE;
        if (b[1] & 0x01) r.buttons |= KBM_BTN_R1;      /* right paddle */
        if (b[1] & 0x02) r.buttons |= KBM_BTN_L1;      /* left paddle */
        if (b[1] & 0x04) r.buttons |= KBM_BTN_R2;
        if (b[1] & 0x08) r.buttons |= KBM_BTN_L2;
        if (b[1] & 0x10) r.buttons |= KBM_BTN_CREATE;
        if (b[1] & 0x20) r.buttons |= KBM_BTN_OPTIONS;
        if (b[1] & 0x40) r.buttons |= KBM_BTN_R3;
        if (b[1] & 0x80) r.buttons |= KBM_BTN_L3;
        if (b[3] & 0x10) r.buttons |= KBM_BTN_PS;
        r.steer = (uint16_t)(b[4] | b[5] << 8);
        r.gas = pedal(b[6] * 257u, inv);
        r.brake = pedal(b[7] * 257u, inv);
        r.clutch = pedal(b[8] * 257u, inv);
        switch (b[2] & 0x7f) {
        case 1: r.gear = 1; break;  case 2: r.gear = 2; break;  case 4: r.gear = 3; break;
        case 8: r.gear = 4; break;  case 16: r.gear = 5; break; case 32: r.gear = 6; break;
        case 64: r.gear = 7; break; default: r.gear = 0; break;
        }
        r.dial = b[3] & 0x02 ? 1 : b[3] & 0x04 ? -1 : 0;
    } else if (mode == KBM_WHEEL_XINPUT) {
        /* Xbox 360 report: wheel = left stick X, gas = right trigger, brake = left trigger */
        if (n < 14 || b[0] != 0x00 || b[1] < 0x0e) return 0;
        if (b[2] & 0x01) r.buttons |= KBM_BTN_UP;
        if (b[2] & 0x02) r.buttons |= KBM_BTN_DOWN;
        if (b[2] & 0x04) r.buttons |= KBM_BTN_LEFT;
        if (b[2] & 0x08) r.buttons |= KBM_BTN_RIGHT;
        if (b[2] & 0x10) r.buttons |= KBM_BTN_OPTIONS;
        if (b[2] & 0x20) r.buttons |= KBM_BTN_CREATE;
        if (b[2] & 0x40) r.buttons |= KBM_BTN_L3;
        if (b[2] & 0x80) r.buttons |= KBM_BTN_R3;
        if (b[3] & 0x01) r.buttons |= KBM_BTN_L1;
        if (b[3] & 0x02) r.buttons |= KBM_BTN_R1;
        if (b[3] & 0x04) r.buttons |= KBM_BTN_PS;
        if (b[3] & 0x10) r.buttons |= KBM_BTN_CROSS;
        if (b[3] & 0x20) r.buttons |= KBM_BTN_CIRCLE;
        if (b[3] & 0x40) r.buttons |= KBM_BTN_SQUARE;
        if (b[3] & 0x80) r.buttons |= KBM_BTN_TRIANGLE;
        r.brake = pedal(b[4] * 257u, inv);
        r.gas = pedal(b[5] * 257u, inv);
        r.steer = (uint16_t)((int)(int16_t)(b[6] | b[7] << 8) + 32768);
    } else {
        return 0;
    }
    *o = r;
    return 1;
}

int kbm_wheel_degrees(const KbmWheelCfg *c, int layer) {
    int d = layer == KBM_LAYER_BIKE ? c->deg_bike : layer == KBM_LAYER_AIR ? c->deg_air : c->deg_car;
    return d < 40 ? 40 : d > 1080 ? 1080 : d;
}

static uint8_t to_trigger(double v, double adz) {
    const double inner = 0.02;
    if (v <= inner) return 0;
    v = (v - inner) / (1.0 - inner);
    double o = adz + (1.0 - adz) * v;
    int t = (int)(o * 255.0 + 0.5);
    return (uint8_t)(t > 255 ? 255 : t);
}

void kbm_wheel_shape(const KbmWheelRaw *r, const KbmWheelCfg *c, int layer, int hw_deg, int axes_on, KbmPadState *o) {
    memset(o, 0, sizeof(*o));
    o->connected = 1;
    o->buttons = r->buttons;
    o->lx = o->ly = o->rx = o->ry = 128;
    if (r->buttons & KBM_BTN_L2) o->l2 = 255;
    if (r->buttons & KBM_BTN_R2) o->r2 = 255;
    if (!axes_on) return;
    double adz = c->adz / 100.0, padz = c->pedal_adz / 100.0;
    if (adz < 0) adz = 0; else if (adz > 0.6) adz = 0.6;
    if (padz < 0) padz = 0; else if (padz > 0.6) padz = 0.6;
    /* soft lock: the wheel's own range spans the axis; the vehicle's rotation is full stick */
    int span = hw_deg > 0 ? hw_deg : 900, lock = kbm_wheel_degrees(c, layer);
    if (lock > span) lock = span;
    double phys = ((double)r->steer - 32768.0) / 32768.0 * span / 2.0;
    double v = phys / (lock / 2.0);
    double s = v < 0 ? -1.0 : 1.0, m = v < 0 ? -v : v;
    const double inner = 0.01;                    /* ~1 degree around centre: no jitter */
    if (m > 1.0) m = 1.0;
    if (m > inner) {
        m = (m - inner) / (1.0 - inner);
        double out = adz + (1.0 - adz) * m;
        int x = 128 + (int)(s * out * 127.0 + (s > 0 ? 0.5 : -0.5));
        o->lx = (uint8_t)(x < 0 ? 0 : x > 255 ? 255 : x);
    }
    uint8_t gas = to_trigger(r->gas / 65535.0, padz), brake = to_trigger(r->brake / 65535.0, padz);
    if (c->shifter_reverse && r->gear == 7) { uint8_t t = gas; gas = brake; brake = t; }
    if (gas > o->r2) o->r2 = gas;
    if (brake > o->l2) o->l2 = brake;
}

static void tm_cmd(uint8_t o[KBM_TM_CMD_LEN], uint8_t cmd, uint8_t code, int v16, int has_v) {
    memset(o, 0, KBM_TM_CMD_LEN);
    o[0] = 0x60; o[1] = cmd; o[2] = code;
    if (has_v) { o[3] = (uint8_t)(v16 & 0xff); o[4] = (uint8_t)((v16 >> 8) & 0xff); }
}
void kbm_wheel_tm_open(uint8_t o[KBM_TM_CMD_LEN], int open) { tm_cmd(o, 0x01, open ? 0x05 : 0x00, 0, 0); }
void kbm_wheel_tm_gain(uint8_t o[KBM_TM_CMD_LEN], int pct) {
    if (pct < 0) pct = 0; else if (pct > 100) pct = 100;
    tm_cmd(o, 0x02, (uint8_t)((pct * 0xffff / 100) >> 8), 0, 0);
}
void kbm_wheel_tm_range(uint8_t o[KBM_TM_CMD_LEN], int deg) {
    if (deg < 40) deg = 40; else if (deg > 1080) deg = 1080;
    tm_cmd(o, 0x08, 0x11, deg * 0x3c, 1);
}
void kbm_wheel_tm_spring(uint8_t o[2][KBM_TM_CMD_LEN], int pct) {
    if (pct < 0) pct = 0; else if (pct > 100) pct = 100;
    tm_cmd(o[0], 0x08, 0x04, 0x01, 1);
    tm_cmd(o[1], 0x08, 0x03, pct * 0xffff / 100, 1);
}

void kbm_wheel_cmd_range(uint8_t o[7], int deg) {
    if (deg < 40) deg = 40; else if (deg > 900) deg = 900;
    uint8_t c[7] = { 0xf8, 0x81, (uint8_t)(deg & 0xff), (uint8_t)(deg >> 8), 0, 0, 0 };
    memcpy(o, c, 7);
}

int kbm_wheel_cmd_spring(uint8_t o[2][7], int pct) {
    memset(o, 0, 14);
    if (pct <= 0) { o[0][0] = 0xf5; return 1; }
    if (pct > 100) pct = 100;
    /* lg4ff_set_autocenter_default, non-MOMO wheel */
    uint32_t mag = (uint32_t)pct * 0xffffu / 100u, a, b;
    if (mag <= 0xaaaa) { a = 0x0c * mag; b = 0x80 * mag; }
    else { a = 0x0c * 0xaaaa + 0x06 * (mag - 0xaaaa); b = 0x80 * 0xaaaa + 0xff * (mag - 0xaaaa); }
    a >>= 1;
    o[0][0] = 0xfe; o[0][1] = 0x0d;
    o[0][2] = o[0][3] = (uint8_t)(a / 0xaaaa);
    o[0][4] = (uint8_t)(b / 0xaaaa);
    o[1][0] = 0x14;
    return 2;
}

int kbm_wheel_cmd_native_switch(const KbmWheelId *id, uint8_t o[2][7], int *report_id) {
    memset(o, 0, 14);
    *report_id = 0;
    uint8_t native = id->g923 ? 0x07 : 0x05;
    if (id->mode == KBM_WHEEL_COMPAT) {
        uint8_t a[7] = { 0xf8, 0x0a, 0, 0, 0, 0, 0 };              /* revert mode upon USB reset */
        uint8_t b[7] = { 0xf8, 0x09, native, 0x01, 0x01, 0, 0 };   /* switch to native, with detach */
        memcpy(o[0], a, 7); memcpy(o[1], b, 7);
        return 2;
    }
    if (id->mode == KBM_WHEEL_G923_PS) {
        uint8_t b[7] = { 0xf8, 0x09, 0x07, 0x01, 0x01, 0, 0 };
        memcpy(o[0], b, 7);
        *report_id = 0x30;
        return 1;
    }
    return 0;
}
