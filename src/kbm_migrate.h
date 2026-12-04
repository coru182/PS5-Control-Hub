/*
 * PS5 Control Hub — one-time copy of the settings folder from its PS5 KBM Bridge name.
 *
 * v0.21 keeps its settings in /data/ps5-control-hub instead of /data/ps5-kbm. On the first start
 * (the new folder doesn't exist yet) the old folder's files are copied: config.ini,
 * gta6_vehicles.txt, profiles/<id>.json and anything else at those two levels. Nothing is moved
 * or overwritten, so an older version still finds its own settings. launch.ini is a one-shot hint
 * from a launcher and is not copied.
 */
#pragma once
#include <stddef.h>

/* Returns the files copied (0 = nothing to do: no old folder, or the new one already exists),
 * or -1 if the new folder could not be created. msg gets one line for the log (empty if 0). */
int kbm_migrate_settings(const char *old_dir, const char *new_dir, char *msg, size_t n);
