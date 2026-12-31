/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "kbm_hidfix.h"
#include <string.h>

#define KBM_HID16_RUN   24      /* reports in a row before an unknown mouse is switched */
#define KBM_CARRY_MAX   508     /* at most 4 reports' worth of leftover movement */

static int clamp_carry(int *carry, int v) {
    v += *carry;
    int o = v > 127 ? 127 : v < -127 ? -127 : v;
    int rest = v - o;
    *carry = rest > KBM_CARRY_MAX ? KBM_CARRY_MAX : rest < -KBM_CARRY_MAX ? -KBM_CARRY_MAX : rest;
    return o;
}

static const struct { uint16_t vid, pid; int mode, locked; } k_hid16[] = {
    { 0x1532, 0x00b9, KBM_MFMT_HID16, 1 },    /* Razer Basilisk V3 X HyperSpeed receiver (issue #4) */
    { 0x04d9, 0xfc7a, KBM_MFMT_HID16B, 0 },   /* Redragon K1NG M724 (issue #9); Holtek chip, so still left if byte 1 moves */
};

void kbm_mouse_fmt_init(KbmMouseFmt *f, uint16_t vid, uint16_t pid) {
    memset(f, 0, sizeof(*f));
    for (size_t i = 0; i < sizeof(k_hid16) / sizeof(k_hid16[0]); ++i)
        if (k_hid16[i].vid == vid && k_hid16[i].pid == pid) { f->mode = k_hid16[i].mode; f->known = k_hid16[i].locked; }
}

/* lo/hi hold a small sign-extended int16 (what a slow-to-normal move looks like) */
static int small16(uint8_t lo, uint8_t hi) { return (hi == 0x00 && lo < 0x80) || (hi == 0xff && lo >= 0x80); }

static void reset_runs(KbmMouseFmt *f) { f->run = f->seen45 = f->seen67 = 0; f->runb = f->seenbx = f->seenby = 0; }

static int convert(KbmMouseFmt *f, const uint8_t *r, int xo, int wheel, uint8_t out[4]) {
    int dx = (int16_t)(r[xo] | (r[xo + 1] << 8));
    int dy = (int16_t)(r[xo + 2] | (r[xo + 3] << 8));
    out[0] = r[0];
    out[1] = (uint8_t)(int8_t)clamp_carry(&f->carry_x, dx);
    out[2] = (uint8_t)(int8_t)clamp_carry(&f->carry_y, dy);
    out[3] = r[wheel];
    return 1;
}


int kbm_mouse_fix(KbmMouseFmt *f, const uint8_t *r, size_t n, uint8_t out[4], int *switched) {
    if (switched) *switched = 0;
    if (!r || n < 3) return 0;
    if (f->known) return n >= 8 ? convert(f, r, 4, 3, out) : 0;

    /* X/Y-at-2 layout: byte 1 never moves, both pairs look like small int16 */
    if (f->mode == KBM_MFMT_HID16B) {
        if (n >= 7 && !r[1]) return convert(f, r, 2, 6, out);
        if (r[1]) {                                 /* byte 1 moved: a boot mouse after all */
            if (switched) *switched = KBM_MFMT_BOOT;
            f->mode = KBM_MFMT_BOOT; reset_runs(f); f->carry_x = f->carry_y = 0;
        }
        return 0;
    }
    if (n >= 7) {
        if (!r[1] && small16(r[2], r[3]) && small16(r[4], r[5])) {
            if (r[2] | r[3] | r[4] | r[5]) {
                ++f->runb;
                if (r[2] | r[3]) ++f->seenbx;
                if (r[4] | r[5]) ++f->seenby;
            }
        } else {
            f->runb = f->seenbx = f->seenby = 0;
        }
        if (f->runb >= KBM_HID16_RUN && f->seenbx >= 4 && f->seenby >= 4) {
            if (switched) *switched = KBM_MFMT_HID16B;
            f->mode = KBM_MFMT_HID16B; f->run = f->seen45 = f->seen67 = 0; f->carry_x = f->carry_y = 0;
            return convert(f, r, 2, 6, out);
        }
    }

    if (r[1] || r[2]) {                             /* boot X/Y moved: it is a boot mouse */
        if (f->mode != KBM_MFMT_BOOT && switched) *switched = KBM_MFMT_BOOT;
        f->mode = KBM_MFMT_BOOT; f->run = f->seen45 = f->seen67 = 0; f->carry_x = f->carry_y = 0;
        return 0;
    }
    if (f->mode != KBM_MFMT_HID16) {
        if (n >= 8 && memcmp(r + 4, f->last, 4) != 0 && (r[4] | r[5] | r[6] | r[7])) {
            ++f->run;
            if (r[4] | r[5]) ++f->seen45;
            if (r[6] | r[7]) ++f->seen67;
            if (f->run >= KBM_HID16_RUN && f->seen45 >= 4 && f->seen67 >= 4) {   /* both X and Y moved */
                f->mode = KBM_MFMT_HID16;
                if (switched) *switched = KBM_MFMT_HID16;
            }
        } else if (n < 8) {
            f->run = f->seen45 = f->seen67 = 0;
        }
        if (n >= 8) memcpy(f->last, r + 4, 4);
        if (f->mode != KBM_MFMT_HID16) return 0;
    }
    if (n < 8) return 0;
    return convert(f, r, 4, 3, out);
}

int kbm_keyboard_ignore(size_t n, int device_has_mouse) {
    if (n < 8) return 1;
    if (n > 8 && device_has_mouse) return 1;
    return 0;
}
