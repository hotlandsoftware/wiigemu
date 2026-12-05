#pragma once
#include <stdbool.h>
#include "gemu/wii.h"

/*
 * Wii additions to upstream's gemu/gemu_display.h, implemented by
 * core/src/gemu_display_wii.c for machines that run upstream's own run
 * loop (the IBM 5150): the window is the TV, the keyboard is a USB keyboard,
 * the controllers and an on-screen keyboard, the pointer is the Wii
 * Remote's IR pointer, a USB mouse or the GameCube C stick, and HOME opens
 * the menu bar with a Drives menu for the machine's disk drives.
 */

/* The machine being run: its ROM browser picks the disks Drives > Insert
 * offers.  Call before gemu_display_create(). */
void gemu_display_wii_set_machine(const WiiMachine *m);

/* core/src/monitor_wii.c: Machine > Pause, which upstream run loops see as
 * the monitor's "stop". */
typedef struct GemuMonitor GemuMonitor;
void gemu_monitor_wii_set_paused(GemuMonitor *mon, bool paused);
