/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include "gc_types.h"
typedef void (*kbm_inject_cb)(const ScePadData *pad);
typedef void (*kbm_notify_cb)(const char *fmt, ...);
/* Does NOT create the virtual controller: reads the Logitech receiver first.
 * Also starts the settings server on :8099 and the running-game watcher. */
int kbm_bridge_start(kbm_inject_cb inject, kbm_notify_cb notify);
/* True once kb+mouse produced input and (auto_activate or F8). Never in DIAG. */
int kbm_bridge_activation_requested(void);
/* F12 toggle mode (setting f12_toggle, or a launcher's hint for this session):
 * F12 = virtual DualSense on / off, Shift+F12 = quit. */
int kbm_bridge_f12_toggle(void);
/* Started in standby (launch hint) and not activated yet: no virtual DualSense until F12. */
int kbm_bridge_standby(void);
/* The virtual DualSense could not be created: back to waiting (standby in toggle mode). */
void kbm_bridge_activation_failed(void);
/* F12 (Shift+F12 in toggle mode), /api/stop. */
int kbm_bridge_stop_requested(void);
/* Seconds without keyboard/mouse input while the bridge holds the receiver.
 * Time spent in a native game (receiver handed back) does not count. */
uint32_t kbm_bridge_idle_seconds(void);
/* Configured idle-exit limit in seconds; 0 = never exit on idle. */
uint32_t kbm_bridge_idle_limit_s(void);
void kbm_bridge_enable_injection(void);
void kbm_bridge_disable_injection(void);
/* F6 pause: 1 = the virtual DualSense should be deleted (a real DualSense plays) */
int  kbm_bridge_is_paused(void);
void kbm_bridge_set_paused(int on);
void kbm_bridge_set_vda(int created);
/* Stops threads; hands the receiver back if release_on_exit. Blocks <= 3 s. */
void kbm_bridge_shutdown(void);
/* v0.22 (opt-in setting ds_auto_off): every kernel log line goes here; when a real
 * DualSense should be turned off, take_dsoff returns its device id (0 = nothing to do)
 * and the caller reports what sceMbusDisconnectDevice returned. */
void kbm_bridge_klog_line(const char *line);
uint64_t kbm_bridge_take_dsoff(void);
void kbm_bridge_dsoff_result(uint64_t id, int rc);
/* Pick the Spanish or English text for user-facing messages. */
const char *kbm_tr(const char *es, const char *en);
