/*
 * ROM browser: lists a machine's ROMs from the standard folders, sorted,
 * with the machine's built-in program (if any) pinned to the top - and for
 * a machine with saved setups (gemu/machines_wii.h), "Create new..." and
 * the saved machines under it.  + on a saved machine changes or deletes it.
 */
#include "gemu/wii.h"
#include "gemu/machines_wii.h"
#include "gemu/menu_wii.h"
#include "gemu/input_wii.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MAX_ROMS 512

typedef enum { ENTRY_BUILTIN, ENTRY_CREATE, ENTRY_SAVED, ENTRY_ROM } EntryKind;

typedef struct {
    EntryKind kind;
    char *path;     /* ROM: its path; saved machine: its id */
    char *label;
} RomEntry;

static RomEntry roms[MAX_ROMS];
static int      n_roms;
static char     picked[512];

static void clear_roms(void)
{
    for (int i = 0; i < n_roms; i++) { free(roms[i].path); free(roms[i].label); }
    n_roms = 0;
}

static void add_entry(EntryKind kind, const char *path, const char *label)
{
    if (n_roms >= MAX_ROMS) return;
    for (int i = 0; i < n_roms; i++)              /* same folder reachable twice */
        if (roms[i].kind == kind && roms[i].path && path && !strcasecmp(roms[i].path, path)) return;
    roms[n_roms].kind  = kind;
    roms[n_roms].path  = path ? strdup(path) : NULL;
    roms[n_roms].label = strdup(label);
    n_roms++;
}

static void scan_dir(const WiiMachine *m, const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || !wii_machine_handles(m, e->d_name)) continue;
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
        struct stat st;
        if (stat(path, &st) == 0 && S_ISREG(st.st_mode))
            add_entry(ENTRY_ROM, path, e->d_name);
    }
    closedir(d);
}

static int cmp_entry(const void *a, const void *b)
{
    const RomEntry *x = a, *y = b;
    if (x->kind != y->kind) return (int)x->kind - (int)y->kind;
    return strcasecmp(x->label, y->label);
}

static int n_files;     /* ROMs, not built-in or saved machines */

static void scan(const WiiMachine *m)
{
    clear_roms();
    if (m->builtin_label) add_entry(ENTRY_BUILTIN, NULL, m->builtin_label);
    if (m->config) {
        static WiiSavedInfo saved[WII_SAVED_MAX];
        add_entry(ENTRY_CREATE, NULL, "* Create new... *");
        int n = wii_saved_list(m, saved, WII_SAVED_MAX);
        for (int i = 0; i < n; i++) add_entry(ENTRY_SAVED, saved[i].id, saved[i].name);
    }
    int before = n_roms;
    for (size_t i = 0; wii_rom_dirs[i]; i++) {
        char dir[128];
        snprintf(dir, sizeof(dir), wii_rom_dirs[i], m->name);
        scan_dir(m, dir);
    }
    if (wii_app_dir()[0]) scan_dir(m, wii_app_dir());
    n_files = n_roms - before;
    qsort(roms, (size_t)n_roms, sizeof(roms[0]), cmp_entry);
}

/* Selection is remembered per machine, across runs: the kind and path. */
static const WiiMachine *last_machine;
static EntryKind         last_kind;
static char              last_path[512];

static void remember(const RomEntry *e)
{
    last_kind = e->kind;
    snprintf(last_path, sizeof(last_path), "%s", e->path ? e->path : "");
}

static int find_last(void)
{
    for (int i = 0; i < n_roms; i++)
        if (roms[i].kind == last_kind && !strcmp(roms[i].path ? roms[i].path : "", last_path))
            return i;
    return 0;
}

WiiExit wii_browser_run(const WiiMachine *m, bool can_go_back, const char **rom,
                        const char **saved)
{
    static char picked_id[64];
    *saved = NULL;
    if (m != last_machine) { last_machine = m; last_kind = ENTRY_BUILTIN; last_path[0] = '\0'; }
    scan(m);

    int sel = find_last(), top = 0;
    wii_list_navigate(n_roms, 0, &sel, &top);

    char status[160];
    bool status_err = wii_error()[0] != '\0';
    snprintf(status, sizeof(status), "%s",
             status_err ? wii_error() : wii_storage_ok() ? "" : "No SD/USB storage found");
#ifdef HW_DOL
    if (!status_err && !wii_storage_ok()) snprintf(status, sizeof(status), "No SD card found");
#endif
    status_err = status_err || !wii_storage_ok();
    wii_clear_error();

    char hint[64];
#ifdef HW_RVL
    snprintf(hint, sizeof(hint), "Put ROMs in sd:/gemu/%s/", m->name);
#else
    snprintf(hint, sizeof(hint), "Put ROMs in gemu/%s/ on the SD card", m->name);
#endif
    const char *footer = can_go_back ? "A:Run  B:Back  " WII_KEY_MINUS ":Rescan  " WII_KEY_HOME ":Exit"
                                     : "A:Run  " WII_KEY_MINUS ":Rescan  " WII_KEY_HOME ":Exit";
    const char *footer_saved = can_go_back ? "A:Run  " WII_KEY_PLUS ":Edit  B:Back  " WII_KEY_HOME ":Exit"
                                           : "A:Run  " WII_KEY_PLUS ":Edit  " WII_KEY_HOME ":Exit";

    for (;;) {
        WiiInput in = wii_input_poll(false);
        WiiExit sys = wii_system_exit_requested();
        if (sys != WII_EXIT_NONE)          return sys;
        if (in.pressed & WII_BTN_PAUSE)   return WII_EXIT_TO_LOADER;
        if (can_go_back && (in.pressed & WII_BTN_BACK)) return WII_EXIT_TO_MENU;

        wii_list_navigate(n_roms, in.repeat, &sel, &top);

        if (in.pressed & WII_BTN_MINUS) {      /* - : rescan */
            scan(m);
            sel = top = 0;
            snprintf(status, sizeof(status), "Found %d ROM%s", n_files, n_files == 1 ? "" : "s");
            status_err = false;
        }
        /* Create new..., or + on a saved machine: its settings page */
        const RomEntry *e = n_roms > 0 ? &roms[sel] : NULL;
        if (e && ((e->kind == ENTRY_CREATE && (in.pressed & WII_BTN_ACCEPT)) ||
                  (e->kind == ENTRY_SAVED && (in.pressed & WII_BTN_PLUS)))) {
            remember(e);
            WiiExit why = wii_saved_edit(m, e->kind == ENTRY_SAVED ? e->path : NULL);
            if (why != WII_EXIT_NONE) return why;
            scan(m);                           /* saved, renamed or deleted */
            sel = find_last(), top = 0;
            wii_list_navigate(n_roms, 0, &sel, &top);
            status[0] = '\0';
            continue;
        }
        if (e && (in.pressed & WII_BTN_ACCEPT)) {
            remember(e);
            *rom = NULL;
            if (e->kind == ENTRY_ROM) {
                snprintf(picked, sizeof(picked), "%s", e->path);
                *rom = picked;
            } else if (e->kind == ENTRY_SAVED) {
                snprintf(picked_id, sizeof(picked_id), "%s", e->path);
                *saved = picked_id;
            }
            return WII_EXIT_NONE;
        }

        const char *labels[MAX_ROMS];
        bool        hl[MAX_ROMS];
        for (int i = 0; i < n_roms; i++) { labels[i] = roms[i].label; hl[i] = roms[i].kind != ENTRY_ROM; }
        char title[48];
        snprintf(title, sizeof(title), " %s", m->title ? m->title : m->description);
        wii_list_draw(&(WiiList){
            .post = title, .labels = labels, .highlight = hl, .n = n_roms,
            .empty_hint = n_files == 0 ? hint : NULL,
            .status = status, .status_error = status_err,
            .footer = e && e->kind == ENTRY_SAVED ? footer_saved : footer,
        }, sel, top);
    }
}
