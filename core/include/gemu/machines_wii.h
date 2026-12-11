#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gemu/wii.h"

/*
 * Saved machines: a machine type set up a particular way (memory, video
 * card, disks...) under a name, listed in its ROM browser.
 *
 * They are upstream's Machine Manager files (core/src/machine_manager_gtk.c:
 * <config>/machines/<id>.ini, here <storage>/gemu/machines/<id>.ini), so a
 * machine set up on the PC runs on the Wii and the other way round - a disk
 * path that doesn't exist here is looked for by its file name in the
 * machine's ROM folders.  Keys a machine doesn't use are kept as they are.
 *
 * A machine type offers them with a WiiMachineConfig (WiiMachine.config):
 * its settings as a struct of its own, how they read from and write to the
 * file, the fields the settings page shows, and how to run them.
 */

/* ── The .ini file (GLib GKeyFile syntax) ──────────────────────────────────── */

#define WII_INI_MAX       64
#define WII_INI_VALUE_LEN 512

typedef struct {
    char group[24];
    char key[32];
    char value[WII_INI_VALUE_LEN];   /* as in the file: escaped */
} WiiIniEntry;

typedef struct {
    WiiIniEntry e[WII_INI_MAX];
    int         n;
} WiiIni;

bool        wii_ini_load(const char *path, WiiIni *ini);
bool        wii_ini_save(const char *path, const WiiIni *ini);
/* A string value, unescaped into out; false (out "") if absent or empty. */
bool        wii_ini_get(const WiiIni *ini, const char *group, const char *key,
                        char *out, size_t len);
/* Set a string value (escaped as GLib does); NULL or "" removes the key. */
void        wii_ini_set(WiiIni *ini, const char *group, const char *key, const char *value);
/* String lists ("a;b;"): up to max items of len chars each; the count. */
int         wii_ini_get_list(const WiiIni *ini, const char *group, const char *key,
                             char *items, size_t len, int max);
void        wii_ini_set_list(WiiIni *ini, const char *group, const char *key,
                             const char *items, size_t len, int n);
/* The i-th key of a group (for passing a whole group on); NULL past the end. */
const char *wii_ini_key_at(const WiiIni *ini, const char *group, int i);

/* ── A machine type's settings ─────────────────────────────────────────────── */

typedef enum {
    WII_FIELD_CHOICE,   /* one of choices[]; with only one, not shown (nothing to pick) */
    WII_FIELD_FILE,     /* a file from the machine's ROM folders, or none */
} WiiFieldKind;

typedef struct WiiField {
    const char   *label;
    WiiFieldKind  kind;
    /* CHOICE: NULL-terminated labels, and the settings' index into them */
    const char *const *choices;
    int         (*get)(const void *cfg);
    void        (*set)(void *cfg, int i);
    /* FILE: the path in the settings struct (offset, size), and which files
     * fit (NULL: any with the machine's extensions) */
    size_t        path_offset, path_size;
    bool        (*file_fits)(const char *path, uint64_t size);
    /* NULL: always shown */
    bool        (*shown)(const void *cfg);
    const char   *note;   /* grey text after the value */
} WiiField;

typedef struct WiiMachineConfig {
    const char     *type;       /* the file's [machine] type, e.g. "ibm5150" */
    size_t          size;       /* of the settings struct */
    void          (*defaults)(void *cfg);                       /* a new machine */
    void          (*from_ini)(void *cfg, const WiiIni *ini);
    void          (*to_ini)(const void *cfg, WiiIni *ini);      /* its keys; the rest kept */
    const WiiField *fields;
    int             n_fields;
    /* Run like WiiMachine.run; ini is the whole file (settings it has no
     * field for, e.g. upstream's -M ones). */
    WiiExit       (*run)(const void *cfg, const WiiIni *ini);
} WiiMachineConfig;

/* ── Saved machines ────────────────────────────────────────────────────────── */

#define WII_SAVED_MAX 64

typedef struct {
    char id[64];        /* the file's name, without .ini */
    char name[64];
} WiiSavedInfo;

/* m's saved machines, sorted by name. */
int     wii_saved_list(const WiiMachine *m, WiiSavedInfo *out, int max);

/* The settings page for saved machine id, or a new one (id NULL); returns
 * when it's saved, deleted or left.  WII_EXIT_NONE, or a loader / power-off
 * request. */
WiiExit wii_saved_edit(const WiiMachine *m, const char *id);

/* Run saved machine id (WiiMachine.run's contract). */
WiiExit wii_saved_run(const WiiMachine *m, const char *id);

/* A disk path from a saved machine, as it is here: itself if it exists,
 * else the same file name in m's ROM folders.  False if neither. */
bool    wii_saved_find_file(const WiiMachine *m, const char *path, char *out, size_t len);
