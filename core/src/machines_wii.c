/*
 * Saved machines - see gemu/machines_wii.h.
 *
 * The files are upstream's Machine Manager ones, written by GLib's GKeyFile
 * there: "[group]" lines, "key=value" lines (\s \n \t \r \\ escapes; lists
 * separated and ended by ';', a ';' in an item as \;), '#' comments.  Here
 * they're read and written by hand - comments aren't kept.
 *
 * The settings page lists the name, the machine type's fields and Save
 * (and Delete for a saved one): up/down picks a row, left/right or A
 * changes a choice, A on a file opens a list of the machine's disks, B
 * leaves without saving.
 */
#include "gemu/machines_wii.h"
#include "gemu/menu_wii.h"
#include "gemu/video_wii.h"
#include "gemu/input_wii.h"
#include "gemu/util.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define GW WII_VIDEO_GLYPH16_W
#define GH WII_VIDEO_GLYPH16_H

/* ── The .ini file ─────────────────────────────────────────────────────────── */

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = '\0';
    return s;
}

bool wii_ini_load(const char *path, WiiIni *ini)
{
    ini->n = 0;
    FILE *f = fopen(path, "r");
    if (!f) return false;
    char line[WII_INI_VALUE_LEN + 64], group[24] = "";
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = '\0';      /* a value's trailing spaces are its own */
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == '#') continue;
        if (*s == '[') {
            char *end = strchr(s, ']');
            if (end) { *end = '\0'; snprintf(group, sizeof group, "%s", s + 1); }
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq || !group[0] || ini->n >= WII_INI_MAX) continue;
        *eq = '\0';
        WiiIniEntry *e = &ini->e[ini->n++];
        snprintf(e->group, sizeof e->group, "%s", group);
        snprintf(e->key, sizeof e->key, "%s", trim(s));
        char *v = eq + 1;
        while (*v == ' ' || *v == '\t') v++;       /* GKeyFile: a leading space is \s */
        snprintf(e->value, sizeof e->value, "%s", v);
    }
    fclose(f);
    return true;
}

bool wii_ini_save(const char *path, const WiiIni *ini)
{
    gemu_ensure_parent_dir(path);
    FILE *f = fopen(path, "w");
    if (!f) return false;
    /* each group's keys together, the groups in the order they came */
    for (int g = 0; g < ini->n; g++) {
        bool first = true;
        for (int i = 0; i < g && first; i++) first = strcmp(ini->e[i].group, ini->e[g].group) != 0;
        if (!first) continue;
        fprintf(f, "%s[%s]\n", g ? "\n" : "", ini->e[g].group);
        for (int i = g; i < ini->n; i++)
            if (!strcmp(ini->e[i].group, ini->e[g].group))
                fprintf(f, "%s=%s\n", ini->e[i].key, ini->e[i].value);
    }
    bool ok = !ferror(f);
    return fclose(f) == 0 && ok;
}

static WiiIniEntry *find(const WiiIni *ini, const char *group, const char *key)
{
    for (int i = 0; i < ini->n; i++)
        if (!strcmp(ini->e[i].group, group) && !strcmp(ini->e[i].key, key))
            return (WiiIniEntry *)&ini->e[i];
    return NULL;
}

/* Unescape s[0..n) into out. */
static void unescape(const char *s, size_t n, char *out, size_t len)
{
    size_t o = 0;
    for (size_t i = 0; i < n && o + 1 < len; i++) {
        char c = s[i];
        if (c == '\\' && i + 1 < n) {
            switch (s[++i]) {
            case 's': c = ' ';  break;
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            default:  c = s[i]; break;          /* \\ and \; */
            }
        }
        out[o++] = c;
    }
    out[o] = '\0';
}

/* Escape s onto out at *o (list: ';' too). */
static void escape(const char *s, bool list, char *out, size_t len, size_t *o)
{
    for (size_t i = 0; s[i] && *o + 3 < len; i++) {
        const char *rep = NULL;
        char c = s[i];
        if (c == '\\') rep = "\\\\";
        else if (c == '\n') rep = "\\n";
        else if (c == '\t') rep = "\\t";
        else if (c == '\r') rep = "\\r";
        else if (c == ' ' && i == 0) rep = "\\s";
        else if (c == ';' && list) rep = "\\;";
        if (rep) { memcpy(out + *o, rep, 2); *o += 2; }
        else out[(*o)++] = c;
    }
    out[*o] = '\0';
}

bool wii_ini_get(const WiiIni *ini, const char *group, const char *key, char *out, size_t len)
{
    const WiiIniEntry *e = find(ini, group, key);
    out[0] = '\0';
    if (e) unescape(e->value, strlen(e->value), out, len);
    return out[0] != '\0';
}

static void set_raw(WiiIni *ini, const char *group, const char *key, const char *raw)
{
    WiiIniEntry *e = find(ini, group, key);
    if (!raw || !raw[0]) {
        if (e) { memmove(e, e + 1, (size_t)(ini->e + ini->n - (e + 1)) * sizeof *e); ini->n--; }
        return;
    }
    if (!e) {
        if (ini->n >= WII_INI_MAX) return;
        e = &ini->e[ini->n++];
        snprintf(e->group, sizeof e->group, "%s", group);
        snprintf(e->key, sizeof e->key, "%s", key);
    }
    snprintf(e->value, sizeof e->value, "%s", raw);
}

void wii_ini_set(WiiIni *ini, const char *group, const char *key, const char *value)
{
    char raw[WII_INI_VALUE_LEN];
    size_t o = 0;
    raw[0] = '\0';
    if (value) escape(value, false, raw, sizeof raw, &o);
    set_raw(ini, group, key, raw);
}

int wii_ini_get_list(const WiiIni *ini, const char *group, const char *key,
                     char *items, size_t len, int max)
{
    const WiiIniEntry *e = find(ini, group, key);
    if (!e) return 0;
    int n = 0;
    const char *s = e->value, *start = s;
    for (;; s++) {
        if (*s == '\\' && s[1]) { s++; continue; }
        if (*s != ';' && *s) continue;
        if (s > start && n < max) unescape(start, (size_t)(s - start), items + (size_t)n++ * len, len);
        if (!*s) break;
        start = s + 1;
    }
    return n;
}

void wii_ini_set_list(WiiIni *ini, const char *group, const char *key,
                      const char *items, size_t len, int n)
{
    char raw[WII_INI_VALUE_LEN];
    size_t o = 0;
    raw[0] = '\0';
    for (int i = 0; i < n; i++) {
        escape(items + (size_t)i * len, true, raw, sizeof raw, &o);
        if (o + 1 < sizeof raw) { raw[o++] = ';'; raw[o] = '\0'; }
    }
    set_raw(ini, group, key, raw);
}

const char *wii_ini_key_at(const WiiIni *ini, const char *group, int i)
{
    for (int k = 0; k < ini->n; k++)
        if (!strcmp(ini->e[k].group, group) && i-- == 0) return ini->e[k].key;
    return NULL;
}

/* ── Saved machines ────────────────────────────────────────────────────────── */

static void machine_path(const char *id, char *out, size_t len)
{
    char rel[96];
    snprintf(rel, sizeof rel, "machines/%s.ini", id);
    gemu_config_path(out, len, rel);
}

static int by_name(const void *a, const void *b)
{
    return strcasecmp(((const WiiSavedInfo *)a)->name, ((const WiiSavedInfo *)b)->name);
}

int wii_saved_list(const WiiMachine *m, WiiSavedInfo *out, int max)
{
    if (!m->config) return 0;
    char dir[256];
    gemu_config_path(dir, sizeof dir, "machines");
    DIR *d = opendir(dir);
    if (!d) return 0;
    static WiiIni ini;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n < max) {
        size_t len = strlen(e->d_name);
        if (e->d_name[0] == '.' || len < 5 || len - 4 >= sizeof out->id ||
            strcasecmp(e->d_name + len - 4, ".ini")) continue;
        char path[512], type[64];
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (!wii_ini_load(path, &ini) || !wii_ini_get(&ini, "machine", "type", type, sizeof type) ||
            strcmp(type, m->config->type)) continue;
        WiiSavedInfo *s = &out[n++];
        snprintf(s->id, sizeof s->id, "%.*s", (int)(len - 4), e->d_name);
        if (!wii_ini_get(&ini, "machine", "name", s->name, sizeof s->name))
            snprintf(s->name, sizeof s->name, "%s", s->id);
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof *out, by_name);
    return n;
}

/* A new machine's file name: the type, then type-2, type-3... (as upstream). */
static void new_id(const char *type, char *id, size_t len)
{
    for (int n = 1; ; n++) {
        if (n == 1) snprintf(id, len, "%s", type);
        else        snprintf(id, len, "%s-%d", type, n);
        char path[256];
        struct stat st;
        machine_path(id, path, sizeof path);
        if (stat(path, &st) != 0) return;
    }
}

bool wii_saved_find_file(const WiiMachine *m, const char *path, char *out, size_t len)
{
    struct stat st;
    if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) { snprintf(out, len, "%s", path); return true; }
    const char *base = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') base = p + 1;
    if (!*base) return false;
    for (size_t i = 0; wii_rom_dirs[i]; i++) {
        char dir[128];
        snprintf(dir, sizeof dir, wii_rom_dirs[i], m->name);
        snprintf(out, len, "%s/%s", dir, base);
        if (stat(out, &st) == 0 && S_ISREG(st.st_mode)) return true;
    }
    out[0] = '\0';
    return false;
}

WiiExit wii_saved_run(const WiiMachine *m, const char *id)
{
    static WiiIni ini;
    char path[256];
    machine_path(id, path, sizeof path);
    if (!m->config || !wii_ini_load(path, &ini)) {
        wii_set_error("Can't read %s", path);
        return WII_EXIT_TO_MENU;
    }
    void *cfg = calloc(1, m->config->size);
    if (!cfg) return WII_EXIT_TO_MENU;
    m->config->defaults(cfg);
    m->config->from_ini(cfg, &ini);
    WiiExit why = m->config->run(cfg, &ini);
    free(cfg);
    return why;
}

/* ── Picking a file ────────────────────────────────────────────────────────── */

#define MAX_FILES 256

static char *files[MAX_FILES];
static int   n_files;

static int by_file_name(const void *a, const void *b)
{
    const char *x = strrchr(*(char *const *)a, '/'), *y = strrchr(*(char *const *)b, '/');
    return strcasecmp(x ? x + 1 : *(char *const *)a, y ? y + 1 : *(char *const *)b);
}

static void scan_files(const WiiMachine *m, const WiiField *f, const char *dir)
{
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL && n_files < MAX_FILES) {
        if (e->d_name[0] == '.' || !wii_machine_handles(m, e->d_name)) continue;
        char path[512];
        struct stat st;
        snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
        if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) continue;
        if (f->file_fits && !f->file_fits(path, (uint64_t)st.st_size)) continue;
        bool dup = false;
        for (int i = 0; i < n_files && !dup; i++) dup = !strcasecmp(files[i], path);
        if (!dup) files[n_files++] = strdup(path);
    }
    closedir(d);
}

/* Pick a file for field f into path (size len); "" = none.  False if left. */
static bool pick_file(const WiiMachine *m, const WiiField *f, char *path, size_t len, WiiExit *why)
{
    for (int i = 0; i < n_files; i++) free(files[i]);
    n_files = 0;
    for (size_t i = 0; wii_rom_dirs[i]; i++) {
        char dir[128];
        snprintf(dir, sizeof dir, wii_rom_dirs[i], m->name);
        scan_files(m, f, dir);
    }
    qsort(files, (size_t)n_files, sizeof *files, by_file_name);

    const int n = n_files + 1;               /* (none) first */
    const char *labels[MAX_FILES + 1];
    bool hl[MAX_FILES + 1] = { true };
    labels[0] = "* None *";
    int sel = 0, top = 0;
    for (int i = 0; i < n_files; i++) {
        const char *b = strrchr(files[i], '/');
        labels[i + 1] = b ? b + 1 : files[i];
        if (!strcmp(files[i], path)) sel = i + 1;
    }
    wii_list_navigate(n, 0, &sel, &top);
    char title[48], hint[64];
    snprintf(title, sizeof title, " %s", f->label);
    snprintf(hint, sizeof hint, "No disk images here: put them in gemu/%s/", m->name);
    wii_input_flush();
    for (;;) {
        WiiInput in = wii_input_poll(false);
        WiiExit sys = wii_system_exit_requested();
        if (sys != WII_EXIT_NONE) { *why = sys; return false; }
        if (in.pressed & WII_BTN_BACK) { wii_input_flush(); return false; }
        wii_list_navigate(n, in.repeat, &sel, &top);
        if (in.pressed & WII_BTN_ACCEPT) {
            snprintf(path, len, "%s", sel ? files[sel - 1] : "");
            wii_input_flush();
            return true;
        }
        wii_list_draw(&(WiiList){
            .post = title, .labels = labels, .highlight = hl, .n = n,
            .empty_hint = n_files ? NULL : hint,
            .footer = "A:Choose  B:Back",
        }, sel, top);
    }
}

/* ── The settings page ─────────────────────────────────────────────────────── */

enum { ROW_NAME = -1, ROW_SAVE = -2, ROW_DELETE = -3 };

static int choice_count(const WiiField *f)
{
    int n = 0;
    while (f->choices[n]) n++;
    return n;
}

static const char *base_name(const char *path)
{
    const char *b = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\' || *p == ':') b = p + 1;
    return b;
}

WiiExit wii_saved_edit(const WiiMachine *m, const char *id)
{
    const WiiMachineConfig *mc = m->config;
    static WiiIni ini;
    char path[256], name[64] = "", status[300] = "";
    bool status_err = false, confirm_delete = false;
    WiiExit why = WII_EXIT_NONE;

    ini.n = 0;
    void *cfg = calloc(1, mc->size);
    if (!cfg) return WII_EXIT_NONE;
    mc->defaults(cfg);
    if (id) {
        machine_path(id, path, sizeof path);
        if (wii_ini_load(path, &ini)) {
            mc->from_ini(cfg, &ini);
            wii_ini_get(&ini, "machine", "name", name, sizeof name);
        } else {
            snprintf(status, sizeof status, "Can't read %s", path);
            status_err = true;
        }
    }

    int sel = 0;
    wii_input_flush();
    for (;;) {
        /* the rows: name, the fields shown, Save, Delete */
        int rows[64], n = 0;
        rows[n++] = ROW_NAME;
        for (int i = 0; i < mc->n_fields && n < 61; i++) {
            const WiiField *fi = &mc->fields[i];
            if (fi->kind == WII_FIELD_CHOICE && choice_count(fi) < 2) continue;   /* nothing to pick */
            if (!fi->shown || fi->shown(cfg)) rows[n++] = i;
        }
        rows[n++] = ROW_SAVE;
        if (id) rows[n++] = ROW_DELETE;
        if (sel >= n) sel = n - 1;

        WiiInput in = wii_input_poll(false);
        if ((why = wii_system_exit_requested()) != WII_EXIT_NONE) break;
        if (in.pressed & WII_BTN_BACK) break;
        if (in.repeat & WII_BTN_UP)   { sel = (sel + n - 1) % n; confirm_delete = false; }
        if (in.repeat & WII_BTN_DOWN) { sel = (sel + 1) % n; confirm_delete = false; }

        int r = rows[sel];
        const WiiField *f = r >= 0 ? &mc->fields[r] : NULL;
        if (f && f->kind == WII_FIELD_CHOICE) {
            int c = choice_count(f), v = f->get(cfg);
            if (in.repeat & WII_BTN_LEFT)  f->set(cfg, (v + c - 1) % c);
            if (in.repeat & (WII_BTN_RIGHT | WII_BTN_ACCEPT)) f->set(cfg, (v + 1) % c);
        } else if (f && (in.pressed & WII_BTN_ACCEPT)) {
            char *p = (char *)cfg + f->path_offset;
            pick_file(m, f, p, f->path_size, &why);
            if (why != WII_EXIT_NONE) break;
        } else if (r == ROW_NAME && (in.pressed & WII_BTN_ACCEPT)) {
            wii_keyboard(m->description, "Name", name, sizeof name - 1, NULL, NULL);
        } else if (r == ROW_SAVE && (in.pressed & WII_BTN_ACCEPT)) {
            if (!name[0] && !wii_keyboard(m->description, "Name this machine", name,
                                          sizeof name - 1, NULL, NULL)) continue;
            if (!name[0]) continue;
            char new_name[64];
            if (!id) new_id(mc->type, new_name, sizeof new_name);
            machine_path(id ? id : new_name, path, sizeof path);
            wii_ini_set(&ini, "machine", "name", name);
            wii_ini_set(&ini, "machine", "type", mc->type);
            mc->to_ini(cfg, &ini);
            if (wii_ini_save(path, &ini)) break;
            if (!wii_storage_ok()) snprintf(status, sizeof status, "No SD card: machines can't be saved");
            else snprintf(status, sizeof status, "Can't write %s", path);
            status_err = true;
        } else if (r == ROW_DELETE && (in.pressed & WII_BTN_ACCEPT)) {
            if (!confirm_delete) { confirm_delete = true; continue; }
            if (unlink(path) == 0) break;
            snprintf(status, sizeof status, "Can't delete %s", path);
            status_err = true;
            confirm_delete = false;
        }

        /* draw */
        const int W = wii_video_width(), H = wii_video_height();
        const int lx = WII_PAGE_MARGIN, vx = lx + 18 * GW, cols = (W - vx - WII_PAGE_MARGIN) / GW;
        wii_video_clear(WII_COL_BLACK);
        wii_page_title(m->description, id ? name : "New machine");
        int y = WII_PAGE_TITLE_H + 16;
        for (int i = 0; i < n; i++, y += WII_PAGE_ROW + 4) {
            const int ri = rows[i];
            if (ri == ROW_SAVE) y += WII_PAGE_ROW;
            if (i == sel) wii_video_fill(lx - 6, y - 3, W - 2 * lx + 12, WII_PAGE_ROW + 4, WII_COL_SELECT);
            if (ri == ROW_SAVE) {
                wii_page_text(lx, y, WII_COL_ACCENT, id ? "Save" : "Save new machine", 40);
                continue;
            }
            if (ri == ROW_DELETE) {
                wii_page_text(lx, y, confirm_delete ? WII_COL_ERROR : WII_COL_WHITE,
                              confirm_delete ? "Delete - press A again to delete this machine"
                                             : "Delete", 60);
                continue;
            }
            if (ri == ROW_NAME) {
                wii_page_text(lx, y, WII_COL_GREY, "Name", 17);
                wii_page_text(vx, y, name[0] ? WII_COL_WHITE : WII_COL_GREY,
                              name[0] ? name : "(press A to type one)", cols);
                continue;
            }
            const WiiField *fi = &mc->fields[ri];
            wii_page_text(lx, y, WII_COL_GREY, fi->label, 17);
            char val[160];
            uint8_t col = WII_COL_WHITE;
            if (fi->kind == WII_FIELD_CHOICE) {
                snprintf(val, sizeof val, "< %s >", fi->choices[fi->get(cfg)]);
            } else {
                const char *p = (const char *)cfg + fi->path_offset;
                char found[256];
                if (!p[0]) { snprintf(val, sizeof val, "(none)"); col = WII_COL_GREY; }
                else if (wii_saved_find_file(m, p, found, sizeof found))
                    snprintf(val, sizeof val, "%s", base_name(p));
                else { snprintf(val, sizeof val, "%s (not found)", base_name(p)); col = WII_COL_ERROR; }
            }
            int x = wii_page_text(vx, y, col, val, cols);
            if (fi->note) wii_page_text(x + 2 * GW, y, WII_COL_GREY, fi->note, cols - (x - vx) / GW - 2);
        }
        if (status[0])
            wii_page_text(lx, H - WII_PAGE_FOOT_H - WII_PAGE_ROW - 6,
                          status_err ? WII_COL_ERROR : WII_COL_GREY, status, (W - 2 * lx) / GW);
        wii_page_footer(f && f->kind == WII_FIELD_CHOICE ? "Left/Right or A: Change  B: Cancel"
                        : "A: Change  B: Cancel");
        wii_video_present();
    }
    for (int i = 0; i < n_files; i++) free(files[i]);
    n_files = 0;
    free(cfg);
    wii_input_flush();
    return why;
}
