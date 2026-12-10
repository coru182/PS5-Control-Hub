/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "kbm_dsoff.h"
#include <string.h>
#include <stdlib.h>

static uint64_t hex_after(const char *p) {
    uint64_t v = 0; int n = 0;
    for (;; ++p, ++n) {
        char c = *p;
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0 || n >= 16) break;
        v = v << 4 | (uint64_t)d;
    }
    return v;
}

static int int_after(const char *line, const char *key) {
    const char *p = strstr(line, key);
    if (!p) return -1;
    p += strlen(key);
    if (*p < '0' || *p > '9') return -1;
    return atoi(p);
}

int kbm_dev_parse_klog(const char *line, KbmDevEvent *e) {
    memset(e, 0, sizeof(*e));
    if (!line) return 0;
    if (strstr(line, "DEVICE_ADDED")) e->event = KBM_DEV_ADDED;
    else if (strstr(line, "DEVICE_REMOVED") || strstr(line, "DEVICE_DELETED")) e->event = KBM_DEV_REMOVED;
    else return 0;
    const char *p = strstr(line, "DeviceId:0x");
    if (!p) p = strstr(line, "deviceId=0x");
    if (!p) p = strstr(line, "deviceId:0x");
    if (!p) return 0;
    e->id = hex_after(p + 11);
    if (!e->id) return 0;
    e->battery = int_after(line, "capabilityBattery:");
    e->subtype = int_after(line, "subType:");
    return 1;
}

static int find(const uint64_t *a, int n, uint64_t id) {
    for (int i = 0; i < n; ++i) if (a[i] == id) return i;
    return -1;
}

int kbm_ds_track(KbmDsTracker *t, const KbmDevEvent *e) {
    if (!e || !e->id) return 0;
    int i = find(t->on, t->n_on, e->id);
    if (e->event == KBM_DEV_REMOVED) {
        if (i < 0) return 0;
        t->on[i] = t->on[--t->n_on];
        return 1;
    }
    if (e->event != KBM_DEV_ADDED) return 0;
    if (e->subtype == 22 || e->battery != 1) return 0;   /* virtual device, wheel, keyboard... */
    if (i >= 0) return 0;
    if (t->n_on >= KBM_DS_MAX) memmove(t->on, t->on + 1, sizeof(t->on[0]) * --t->n_on);
    t->on[t->n_on++] = e->id;
    return 1;
}

uint64_t kbm_ds_pick(const KbmDsTracker *t) {
    for (int i = 0; i < t->n_on; ++i)
        if (find(t->done, t->n_done, t->on[i]) < 0) return t->on[i];
    return 0;
}

void kbm_ds_mark_done(KbmDsTracker *t, uint64_t id) {
    if (!id || find(t->done, t->n_done, id) >= 0) return;
    if (t->n_done >= KBM_DS_MAX) memmove(t->done, t->done + 1, sizeof(t->done[0]) * --t->n_done);
    t->done[t->n_done++] = id;
}

int kbm_ds_is_done(const KbmDsTracker *t, uint64_t id) { return find(t->done, t->n_done, id) >= 0; }
