/* SPDX-License-Identifier: GPL-3.0-or-later
 * GTA VI (PPSA38500 v01.002.001): 1:1 raw mouse aim and live vehicle detection.
 *
 * Raw aim, the camera hook, its code cave and the in-vehicle flag were reverse
 * engineered by soldsawn (https://github.com/soldsawn/ps5-gta6-rawaim, GPL-3.0).
 * This port adds: a check that the cave and state memory are free (other GTA VI
 * patches use the same .text padding), a stale-process guard before any write,
 * read-only vehicle detection that works without the hook, and per-vehicle-class
 * mode learning (car / bike / aircraft) from the vehicle's C++ vtable.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define GTA6_TITLE_ID "PPSA38500"

enum {
    GTA6_ST_OFF = 0,        /* not GTA VI / not running */
    GTA6_ST_WAITING,        /* GTA VI has focus, process not found yet */
    GTA6_ST_UNSUPPORTED,    /* camera code doesn't match v01.002.001: nothing read or written */
    GTA6_ST_BLOCKED,        /* another patch uses our cave / state memory: detection only */
    GTA6_ST_DETECT,         /* vehicle detection only (game hooks turned off) */
    GTA6_ST_ATTACHED,       /* hook installed, raw aim paused (menu, pointer, F7, weapon wheel) */
    GTA6_ST_ACTIVE,         /* 1:1 raw aim */
};

typedef struct {
    int state;              /* GTA6_ST_* */
    int in_vehicle;         /* -1 unknown, 0 on foot, 1 in a vehicle */
    int in_menu;            /* -1 unknown (no hook), 0 gameplay camera running, 1 paused / map / menu */
    uint32_t vehicle_class; /* vtable RVA of the current vehicle, 0 = none / unknown */
    int learned_layer;      /* KBM layer remembered for this vehicle class, -1 = none */
} Gta6Info;

/* Call often (inject thread). Attaches / detaches by itself; cheap when nothing changes. */
void gta6_poll(uint64_t now_ns, int is_gta6_title, int hooks_allowed);
/* want = every condition for raw aim is met except the hook itself. Returns 1 when raw aim is on. */
int  gta6_set_wanted(int want);
void gta6_info(Gta6Info *out);
const char *gta6_state_name(int st);
/* Mouse report from the owning mouse; only does anything while raw aim is on. */
void gta6_feed(int dx, int dy, int sens, int yratio, int ads_pct, int invert_y, int l2_held);
/* Remember the KBM layer the player picked for the current vehicle class. */
void gta6_learn_layer(uint32_t vehicle_class, int layer);
/* Load / save the learned vehicle classes (watch loop, not the inject thread). */
void gta6_load_learned(const char *path);
void gta6_save_learned_if_dirty(const char *path);
/* v0.27 gear finder (read only): while on, every 250 ms in a vehicle, append a
 * snapshot of the current CVehicle (GTA6_SCAN_LEN bytes) plus what we sent
 * (throttle, brake, steering, wheel gear) to `path`. action: 1 start (new file),
 * 0 stop, -1 status only. Writes a one-line status to msg. Returns 1 while on. */
#define GTA6_SCAN_LEN   0x4000
#define GTA6_SCAN_MAX   (64u * 1024 * 1024)
int  gta6_gearscan(int action, const char *path, char *msg, size_t n);
/* What the game got this frame (inject thread, cheap). */
void gta6_note_input(int r2, int l2, int lx, int wheel_gear);
/* Undo the hook (if the game is still alive) before the payload exits. */
void gta6_shutdown(void);
