/*
 * Upstream's monitor (gemu/monitor.h) without a console: the Wii has no
 * command line, so there are no commands, breakpoints or stepping, and the
 * machine is only paused by the HOME menu bar's Machine > Pause, which the
 * display sets here (gemu_monitor_wii_set_paused) so run loops see "stop".
 *
 * What machines register is still kept where a front end needs it: the
 * media devices (drives' change / eject, read by the Wii's Drives menu
 * through gemu_monitor_media_count() / _get(), as desktop GEMU's Blocks
 * menu does), and gemu_monitor_printf() goes to stdout (USB Gecko /
 * Dolphin's log).
 */
#include "gemu/monitor.h"
#include "gemu/display_wii.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_MEDIA 8

struct GemuMonitor {
    GemuMediaDevice media[MAX_MEDIA];
    int             n_media;
    bool            paused;          /* Machine > Pause (gemu/display_wii.h) */
};

GemuMonitor *gemu_monitor_create(void)  { return calloc(1, sizeof(GemuMonitor)); }
void gemu_monitor_destroy(GemuMonitor *mon) { free(mon); }

void gemu_monitor_start(GemuMonitor *mon) { (void)mon; }
void gemu_monitor_stop(GemuMonitor *mon)  { (void)mon; }

GemuMonCmd gemu_monitor_poll(GemuMonitor *mon) { (void)mon; return GEMU_MON_NONE; }
bool       gemu_monitor_is_paused(const GemuMonitor *mon) { return mon && mon->paused; }
void       gemu_monitor_wii_set_paused(GemuMonitor *mon, bool paused) { if (mon) mon->paused = paused; }
uint32_t   gemu_monitor_step_count(const GemuMonitor *mon) { (void)mon; return 0; }
void       gemu_monitor_shutdown_or_pause(GemuMonitor *mon, bool no_shutdown)
{ (void)mon; (void)no_shutdown; }

void gemu_monitor_printf(const GemuMonitor *mon, const char *fmt, ...)
{
    (void)mon;
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

/* Commands, memory views, CPU state, screendumps: nothing to run them. */
bool gemu_monitor_bind(GemuMonitor *mon, const char *name, GemuMonHandler fn, void *ud)
{ (void)mon; (void)name; (void)fn; (void)ud; return true; }
void gemu_monitor_set_memory(GemuMonitor *mon, const GemuMonMemory *mem)
{ (void)mon; (void)mem; }
void gemu_monitor_set_cpu_state_cb(GemuMonitor *mon, void (*cb)(void *, char *, size_t), void *ud)
{ (void)mon; (void)cb; (void)ud; }
void gemu_monitor_set_screendump_cb(GemuMonitor *mon, bool (*cb)(void *, const char *), void *ud)
{ (void)mon; (void)cb; (void)ud; }
void gemu_monitor_attach_machine(GemuMonitor *mon, GemuMachine *m, const char *default_space)
{ (void)mon; (void)m; (void)default_space; }

bool gemu_monitor_check_exec(GemuMonitor *mon, uint32_t addr)  { (void)mon; (void)addr; return false; }
bool gemu_monitor_check_read(GemuMonitor *mon, uint32_t addr)  { (void)mon; (void)addr; return false; }
bool gemu_monitor_check_write(GemuMonitor *mon, uint32_t addr) { (void)mon; (void)addr; return false; }
bool gemu_monitor_has_exec_breakpoints(const GemuMonitor *mon) { (void)mon; return false; }

/* ── Media ──────────────────────────────────────────────────────────────── */

bool gemu_monitor_register_media(GemuMonitor *mon, const GemuMediaDevice *dev)
{
    if (!mon || mon->n_media >= MAX_MEDIA) return false;
    mon->media[mon->n_media++] = *dev;
    return true;
}

GemuMediaDevice *gemu_monitor_find_media(GemuMonitor *mon, const char *name)
{
    for (int i = 0; mon && i < mon->n_media; i++)
        if (strcmp(mon->media[i].name, name) == 0) return &mon->media[i];
    return NULL;
}

int gemu_monitor_media_count(const GemuMonitor *mon) { return mon ? mon->n_media : 0; }

const GemuMediaDevice *gemu_monitor_media_get(const GemuMonitor *mon, int index)
{
    return mon && index >= 0 && index < mon->n_media ? &mon->media[index] : NULL;
}

/* Screendumps are a monitor command (gemu/screendump.h): none here. */
#include "gemu/screendump.h"
bool gemu_screendump_argb(const char *path, const uint32_t *argb, int w, int h)
{
    (void)path; (void)argb; (void)w; (void)h;
    return false;
}
