/* SPDX-License-Identifier: GPL-3.0-or-later
 * PS5 Control Hub — turn the real DualSense off for a wheel or controller (opt-in, v0.22).
 * Pure C, host-tested.
 *
 * While a real DualSense is on, games listen to it and ignore the virtual one. The PS5
 * writes a line to the kernel log for every controller it adds or removes (Ghostcontrol
 * reads the same lines to find its virtual device: "DEVICE_ADDED ... subType:22 ...
 * capabilityBattery:0 ... DeviceId:0x..."). Real controllers have a battery; the virtual
 * one (subType 22) doesn't. Control Hub remembers the real ones and, when the setting is
 * on and a wheel or controller is in use, asks the PS5 to disconnect each one once
 * (Ghostcontrol's shellui_pad_disconnect_device / sceMbusDisconnectDevice). A controller
 * the user turns back on is never turned off again in the same session.
 */
#pragma once
#include <stdint.h>

#define KBM_DEV_ADDED   1
#define KBM_DEV_REMOVED 2

typedef struct {
    int event;        /* KBM_DEV_* */
    uint64_t id;
    int battery;      /* capabilityBattery: 0 / 1, -1 = not in the line */
    int subtype;      /* subType, -1 = not in the line */
} KbmDevEvent;

/* 1 if the line is a device added / removed line with a device id. */
int kbm_dev_parse_klog(const char *line, KbmDevEvent *e);

#define KBM_DS_MAX 8
typedef struct {
    uint64_t on[KBM_DS_MAX];   int n_on;     /* real controllers connected now */
    uint64_t done[KBM_DS_MAX]; int n_done;   /* already turned off once this session */
} KbmDsTracker;

/* Returns 1 if the event changed the list of real controllers. */
int kbm_ds_track(KbmDsTracker *t, const KbmDevEvent *e);
/* Next real controller to turn off (connected, not tried yet), 0 = none. */
uint64_t kbm_ds_pick(const KbmDsTracker *t);
void kbm_ds_mark_done(KbmDsTracker *t, uint64_t id);
int kbm_ds_is_done(const KbmDsTracker *t, uint64_t id);
