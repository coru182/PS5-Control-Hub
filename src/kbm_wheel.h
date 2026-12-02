/* SPDX-License-Identifier: GPL-3.0-or-later
 * Logitech G29 / G923 (PlayStation versions) -> the virtual DualSense.
 *
 * Report layouts and commands come from:
 *  - Linux hid-lg4ff and berarma/new-lg4ff (GPL-2.0): range 0xF8 0x81, centering
 *    spring 0xFE 0x0D + 0x14, spring off 0xF5, native-mode switch 0xF8 0x0A /
 *    0xF8 0x09, report ID 0x30 for commands in PlayStation mode, bcdDevice ids.
 *  - GIMX (matlo, GPL-3.0): the 64-byte PS4-mode report (wheel at byte 43).
 *  - lib-g29: the 12-byte native report.
 * Steering ideas (rotation per vehicle, anti-deadzone, shifter as D/R) come
 * from ikt32's GTAVManualTransmission.
 * Pure C, host-tested; the USB side lives in kbm_bridge.c.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "kbm_engine.h"
#include "kbm_pad.h"

#define KBM_LOGI_VID 0x046d

enum {
    KBM_WHEEL_NONE = 0,
    KBM_WHEEL_PS,          /* G29 with the switch on PS4 (046d:c260): 64-byte DualShock-style reports */
    KBM_WHEEL_NATIVE,      /* G29 native (c24f) or G923 native (c266): 12-byte reports, classic commands */
    KBM_WHEEL_COMPAT,      /* G29 / G923 in "Driving Force" mode (c294): switched to native, then re-plugs */
    KBM_WHEEL_G923_PS,     /* G923 PlayStation mode (c267): switched to native (c266), then re-plugs */
};

typedef struct {
    int mode;              /* KBM_WHEEL_* */
    int g923;              /* 1 = G923, 0 = G29 */
} KbmWheelId;

/* VID/PID/bcdDevice -> wheel, 1 if it's one we drive. */
int kbm_wheel_identify(uint16_t vid, uint16_t pid, uint16_t bcd, KbmWheelId *out);
/* First HID interface with an interrupt IN endpoint (and OUT if present). */
int kbm_wheel_find_iface(const uint8_t *desc, size_t len, KbmPadLayout *out);
const char *kbm_wheel_name(const KbmWheelId *id);

typedef struct {
    uint16_t steer;        /* 0 = full left, 32768 = centre, 65535 = full right */
    uint16_t gas, brake, clutch;   /* 0 = released, 65535 = floored (already un-inverted) */
    uint32_t buttons;      /* KBM_BTN_* */
    int gear;              /* H-shifter: 0 neutral / none, 1..6, 7 = reverse */
    int dial;              /* +1 / -1 while the red dial clicks, else 0 */
} KbmWheelRaw;

/* One input report -> raw state. pedals_inverted: 1 = the pedal reads max when released.
 * Returns 1 when the report was a wheel state. */
int kbm_wheel_parse(int mode, const uint8_t *buf, size_t len, int pedals_inverted, KbmWheelRaw *out);
/* Pedals at rest when the wheel appears: reading near max = inverted (Logitech's default). */
int kbm_wheel_guess_inverted(int mode, const uint8_t *buf, size_t len);

typedef struct {
    int deg_car, deg_bike, deg_air;   /* rotation lock to lock, degrees (40..900) */
    int adz;               /* steering anti-deadzone, % of the stick (jumps past the game's dead zone) */
    int pedal_adz;         /* same for the pedals -> triggers */
    int shifter_reverse;   /* 1 = H-shifter in R: gas pedal = L2 (reverse), brake pedal = R2 */
} KbmWheelCfg;

/* Lock-to-lock rotation for a layer (GTA: car / bike / aircraft; other games: car). */
int kbm_wheel_degrees(const KbmWheelCfg *c, int layer);
/* hw_deg: the range the wheel itself was set to (its axis then spans exactly that), 0 = unknown (900).
 * axes_on = 0 (GTA on foot): steering and pedals rest, buttons still pass. */
void kbm_wheel_shape(const KbmWheelRaw *r, const KbmWheelCfg *c, int layer, int hw_deg, int axes_on, KbmPadState *out);

/* 7-byte classic commands (lg4ff). The caller prefixes 0x30 in PlayStation mode. */
void kbm_wheel_cmd_range(uint8_t out[7], int degrees);
/* pct 0 = spring off (one command), else two commands: strength then "on". Returns the count. */
int  kbm_wheel_cmd_spring(uint8_t out[2][7], int pct);
/* Native-mode switch for compat (c294) or G923 PS (c267) wheels. Returns the count (0 = none).
 * *report_id: 0 = none, 0x30 = prefix it. */
int  kbm_wheel_cmd_native_switch(const KbmWheelId *id, uint8_t out[2][7], int *report_id);
