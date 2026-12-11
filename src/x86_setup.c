/*
 * x86 family setup for the Wii: the IBM 5150.
 *
 * Upstream src/x86_setup.c turns the command line into an X86Config; here
 * it comes from the ROM browser:
 *
 *   ROMs     found by SHA-256 (upstream's romdb, as -rom DIR) in the
 *            machine's folder's roms/, then the folder itself: the BIOS
 *            (the newest found - the fixed disk needs 10/27/82 or later),
 *            Cassette BASIC, the fixed disk adapter's ROM
 *   a disk   the chosen image: a diskette's size goes in drive A:, a bigger
 *            one is the fixed disk C: (adding IBM's adapter); the built-in
 *            entry boots with no disk, into Cassette BASIC.  The rest is
 *            the defaults below: CGA, 256K (POST's memory test takes longer
 *            the more there is), two diskette drives, a Microsoft serial
 *            mouse on COM1.  HOME > Drives changes diskettes.
 *   a saved  machine (gemu/machines_wii.h: "Create new..."): memory, video
 *            card and monitor, diskette drives and disks, fixed disks,
 *            mouse, snapshot - upstream's Machine Manager file for an
 *            ibm5150: [machine] ram, cpu, devices (ibm-fixed-disk,
 *            msmouse[,port=com2]), extra (-vga mda|hercules[,phosphor=],
 *            -snapshot); [media] fda fdb hda hdb; [features] (-M: floppies...)
 *
 * The machine is upstream's machine_ibm5150.c, run by its own loop through
 * the Wii's gemu_display / monitor (core/src/gemu_display_wii.c,
 * monitor_wii.c).
 */
#include "ibm5150.h"
#include "romdb.h"
#include "gemu/drive.h"
#include "gemu/drive_wii.h"
#include "gemu/display_wii.h"
#include "gemu/machines_wii.h"
#include "gemu/sha256.h"
#include "gemu/wii.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static const char *const ibm5150_extensions[] = {
    ".img", ".ima", ".dsk", ".vfd", ".flp", ".hdd", ".hdf", NULL,
};

/* The largest diskette the 5150's drives take (a 360K 5.25"); anything
 * bigger is a fixed disk. */
#define FLOPPY_MAX (360u << 10)

/* ── ROMs ──────────────────────────────────────────────────────────────────── */

typedef struct {
    char        path[X86_MAX_ROM_LOADS][256];
    char        region[X86_MAX_ROM_LOADS][32];
    int         rank[X86_MAX_ROM_LOADS];      /* BIOS: newer is higher */
    int         n;
    bool        have_bios;
} RomScan;

/* BIOS revisions, oldest first (romdb labels). */
static int bios_rank(const char *path)
{
    static const char *const order[] = { "24APR81", "19OCT81", "16AUG82", "27OCT82" };
    uint8_t digest[GEMU_SHA256_DIGEST_LEN];
    char hex[65];
    if (!gemu_sha256_file(path, digest)) return 0;
    gemu_sha256_hex(digest, hex);
    const RomDbEntry *e = romdb_lookup(hex);
    for (int i = 0; e && i < 4; i++)
        if (strstr(e->label, order[i])) return i + 1;
    return 0;
}

static bool add_rom(const char *path, const char *region, uint32_t addr, void *ud)
{
    (void)addr;
    RomScan *sc = ud;
    const char *reg = region ? region : "";
    int rank = strcmp(reg, "bios") == 0 ? bios_rank(path) : 0;
    for (int i = 0; i < sc->n; i++) {
        if (strcmp(sc->region[i], reg) != 0) continue;
        if (rank > sc->rank[i]) {                 /* a newer BIOS replaces an older one */
            snprintf(sc->path[i], sizeof sc->path[i], "%s", path);
            sc->rank[i] = rank;
        }
        return true;
    }
    if (sc->n >= X86_MAX_ROM_LOADS) return false;
    snprintf(sc->path[sc->n], sizeof sc->path[sc->n], "%s", path);
    snprintf(sc->region[sc->n], sizeof sc->region[sc->n], "%s", reg);
    sc->rank[sc->n] = rank;
    sc->n++;
    if (strcmp(reg, "bios") == 0) sc->have_bios = true;
    return true;
}

static bool is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

/* Every storage location's ibm5150/roms/, then ibm5150/, until a BIOS. */
static void find_roms(RomScan *sc)
{
    for (int i = 0; wii_rom_dirs[i] && !sc->have_bios; i++) {
        char dir[256], sub[272];
        snprintf(dir, sizeof dir, wii_rom_dirs[i], "ibm5150");
        snprintf(sub, sizeof sub, "%s/roms", dir);
        if (is_dir(sub)) romdb_load_dir(sub, "ibm5150", add_rom, sc);
        if (!sc->have_bios && is_dir(dir)) romdb_load_dir(dir, "ibm5150", add_rom, sc);
    }
}

/* ── Settings ──────────────────────────────────────────────────────────────── */

typedef enum { MOUSE_NONE, MOUSE_COM1, MOUSE_COM2 } Mouse;

typedef struct {
    int  cpu;                   /* cpus[] */
    int  ram;                   /* ram_kb[] */
    int  vga;                   /* X86VgaType: vgas[] */
    int  phosphor;              /* MdaPhosphor: MDA / Hercules */
    int  floppies;              /* diskette drives, 0-2 */
    char fda[256], fdb[256];    /* their disks ("" none) */
    char hda[256], hdb[256];    /* fixed disks ("" none): IBM's adapter if any */
    int  mouse;                 /* Mouse */
    int  snapshot;              /* disk writes kept in memory only */
} Settings;

/* The 5150 only came with the 8088; machines that offer more list more
 * (the first is the default, left out of the file). */
static const char *const cpus[] = { "8088", NULL };
static const X86CpuType cpu_types[] = { X86_CPU_8088 };

/* Planar 16K-64K, then 32K expansion blocks: the switches stop at 544K
 * (configure_switches()). */
static const unsigned ram_kb[] = { 16, 32, 48, 64, 128, 192, 256, 320, 384, 448, 512, 544 };
static const char *const ram_labels[] = {
    "16K", "32K", "48K", "64K", "128K", "192K", "256K", "320K", "384K", "448K", "512K", "544K", NULL,
};
#define N_RAM ((int)(sizeof ram_kb / sizeof ram_kb[0]))
#define RAM_DEFAULT 6           /* 256K */
#define RAM_FILE_DEFAULT 3      /* 64K: upstream's, for a file without ram= */

static const char *const vgas[] = { "CGA", "MDA", "Hercules", NULL };
static const char *const vga_names[] = { "cga", "mda", "hercules" };
static const char *const phosphors[] = { "Green", "Amber", "White", NULL };
static const char *const phosphor_names[] = { "green", "amber", "white" };
static const char *const floppy_counts[] = { "None", "1", "2", NULL };
static const char *const mice[] = { "None", "COM1", "COM2", NULL };
static const char *const on_off[] = { "Off", "On", NULL };

static void defaults(void *p)
{
    Settings *c = p;
    memset(c, 0, sizeof *c);
    c->ram = RAM_DEFAULT;
    c->vga = X86_VGA_CGA;
    c->phosphor = MDA_PHOSPHOR_GREEN;
    c->floppies = 2;
    c->mouse = MOUSE_COM1;
}

#define GETSET(f)                                                            \
    static int  get_##f(const void *p)  { return ((const Settings *)p)->f; } \
    static void set_##f(void *p, int v) { ((Settings *)p)->f = v; }
GETSET(cpu) GETSET(ram) GETSET(vga) GETSET(phosphor) GETSET(floppies) GETSET(mouse) GETSET(snapshot)

static bool mono(const void *p)       { return x86_vga_mono((X86VgaType)((const Settings *)p)->vga); }
static bool have_a(const void *p)     { return ((const Settings *)p)->floppies >= 1; }
static bool have_b(const void *p)     { return ((const Settings *)p)->floppies >= 2; }
static bool have_c(const void *p)     { return ((const Settings *)p)->hda[0] != '\0'; }
static bool is_floppy(const char *path, uint64_t size) { (void)path; return size <= FLOPPY_MAX; }
static bool is_fixed(const char *path, uint64_t size)  { (void)path; return size > FLOPPY_MAX; }

#define FILE_FIELD(lbl, f, fits, show) \
    { lbl, WII_FIELD_FILE, NULL, NULL, NULL, offsetof(Settings, f), sizeof(((Settings *)0)->f), fits, show, NULL }

static const WiiField fields[] = {
    /* not shown while the 5150 has only the one */
    { "CPU",          WII_FIELD_CHOICE, cpus,          get_cpu,      set_cpu,      0, 0, NULL, NULL, NULL },
    { "Memory",       WII_FIELD_CHOICE, ram_labels,    get_ram,      set_ram,      0, 0, NULL, NULL,
      "more takes POST longer to test" },
    { "Video card",   WII_FIELD_CHOICE, vgas,          get_vga,      set_vga,      0, 0, NULL, NULL, NULL },
    { "Monitor",      WII_FIELD_CHOICE, phosphors,     get_phosphor, set_phosphor, 0, 0, NULL, mono, NULL },
    { "Diskette drives", WII_FIELD_CHOICE, floppy_counts, get_floppies, set_floppies, 0, 0, NULL, NULL,
      NULL },
    FILE_FIELD("  Disk in A:",  fda, is_floppy, have_a),
    FILE_FIELD("  Disk in B:",  fdb, is_floppy, have_b),
    FILE_FIELD("Fixed disk C:", hda, is_fixed,  NULL),
    FILE_FIELD("Fixed disk D:", hdb, is_fixed,  have_c),
    { "Mouse",        WII_FIELD_CHOICE, mice,          get_mouse,    set_mouse,    0, 0, NULL, NULL,
      "Microsoft serial mouse" },
    { "Snapshot",     WII_FIELD_CHOICE, on_off,        get_snapshot, set_snapshot, 0, 0, NULL, NULL,
      "On: disk writes are forgotten" },
};

/* ── The file ────────────────────────────────────────────────────────────── */

#define ITEM 128
#define MAX_ITEMS 16

static int find_choice(const char *const *names, int n, const char *s, size_t len)
{
    for (int i = 0; i < n; i++)
        if (strlen(names[i]) == len && !strncmp(names[i], s, len)) return i;
    return -1;
}

/* "256K", "1M", "262144B", a bare number (K, as upstream's x86 -m). */
static unsigned parse_kb(const char *s)
{
    char *end;
    unsigned long v = strtoul(s, &end, 10);
    switch (*end) {
    case 'M': case 'm': return (unsigned)(v << 10);
    case 'G': case 'g': return 1u << 30;
    case 'B': case 'b': return (unsigned)(v >> 10);
    default:            return (unsigned)v;
    }
}

/* extra's words, split on spaces (the -vga and -snapshot ones are ours). */
static int split_words(const char *s, char words[][ITEM], int max)
{
    int n = 0;
    while (*s && n < max) {
        while (*s == ' ') s++;
        size_t len = strcspn(s, " ");
        if (!len) break;
        snprintf(words[n++], ITEM, "%.*s", (int)len, s);
        s += len;
    }
    return n;
}

static void from_ini(void *p, const WiiIni *ini)
{
    Settings *c = p;
    char v[WII_INI_VALUE_LEN];

    c->ram = RAM_FILE_DEFAULT;
    if (wii_ini_get(ini, "machine", "ram", v, sizeof v)) {
        unsigned kb = parse_kb(v);
        c->ram = 0;
        for (int i = 0; i < N_RAM; i++) if (ram_kb[i] <= kb) c->ram = i;
    }
    if (wii_ini_get(ini, "machine", "cpu", v, sizeof v)) {
        int i = find_choice(cpus, (int)(sizeof cpu_types / sizeof cpu_types[0]), v, strlen(v));
        if (i >= 0) c->cpu = i;
    }

    static char items[MAX_ITEMS][ITEM];
    int n = wii_ini_get_list(ini, "machine", "devices", items[0], ITEM, MAX_ITEMS);
    c->mouse = MOUSE_NONE;
    for (int i = 0; i < n; i++)
        if (!strncmp(items[i], "msmouse", 7) && (!items[i][7] || items[i][7] == ','))
            c->mouse = strstr(items[i], "port=com2") ? MOUSE_COM2 : MOUSE_COM1;

    c->vga = X86_VGA_CGA;
    c->phosphor = MDA_PHOSPHOR_GREEN;
    c->snapshot = 0;
    wii_ini_get(ini, "machine", "extra", v, sizeof v);
    n = split_words(v, items, MAX_ITEMS);
    for (int i = 0; i < n; i++) {
        if (!strcmp(items[i], "-snapshot")) c->snapshot = 1;
        if (strcmp(items[i], "-vga") || i + 1 >= n) continue;
        const char *card = items[++i];
        int k = find_choice(vga_names, 3, card, strcspn(card, ","));
        if (k >= 0) c->vga = k;
        const char *ph = strstr(card, "phosphor=");
        if (ph) {
            ph += 9;
            k = find_choice(phosphor_names, 3, ph, strcspn(ph, ","));
            if (k >= 0) c->phosphor = k;
        }
    }

    wii_ini_get(ini, "media", "fda", c->fda, sizeof c->fda);
    wii_ini_get(ini, "media", "fdb", c->fdb, sizeof c->fdb);
    wii_ini_get(ini, "media", "hda", c->hda, sizeof c->hda);
    wii_ini_get(ini, "media", "hdb", c->hdb, sizeof c->hdb);
    if (!c->hda[0] && c->hdb[0]) { memcpy(c->hda, c->hdb, sizeof c->hda); c->hdb[0] = '\0'; }

    /* floppies=0 (or none): as many as there are disks for */
    c->floppies = c->fdb[0] ? 2 : c->fda[0] ? 1 : 0;
    if (wii_ini_get(ini, "features", "floppies", v, sizeof v) && atoi(v) > 0)
        c->floppies = atoi(v) > 2 ? 2 : atoi(v);
}

static void to_ini(const void *p, WiiIni *ini)
{
    const Settings *c = p;
    char v[WII_INI_VALUE_LEN];

    snprintf(v, sizeof v, "%uK", ram_kb[c->ram]);
    wii_ini_set(ini, "machine", "ram", v);
    if (cpus[1]) wii_ini_set(ini, "machine", "cpu", c->cpu ? cpus[c->cpu] : NULL);

    /* devices: the adapter and mouse ours, anything else kept */
    static char items[MAX_ITEMS][ITEM];
    int n = wii_ini_get_list(ini, "machine", "devices", items[0], ITEM, MAX_ITEMS), k = 0;
    for (int i = 0; i < n; i++) {
        bool ours = !strncmp(items[i], "msmouse", 7) || !strncmp(items[i], "ibm-fixed-disk", 14);
        if (!ours && k != i) memcpy(items[k], items[i], ITEM);
        if (!ours) k++;
    }
    if ((c->hda[0] || c->hdb[0]) && k < MAX_ITEMS) snprintf(items[k++], ITEM, "ibm-fixed-disk");
    if (c->mouse != MOUSE_NONE && k < MAX_ITEMS)
        snprintf(items[k++], ITEM, c->mouse == MOUSE_COM2 ? "msmouse,port=com2" : "msmouse");
    wii_ini_set_list(ini, "machine", "devices", items[0], ITEM, k);
    wii_ini_set(ini, "machine", "devices_include_defaults", "true");

    /* extra: -vga and -snapshot ours, other words kept */
    wii_ini_get(ini, "machine", "extra", v, sizeof v);
    n = split_words(v, items, MAX_ITEMS);
    char out[WII_INI_VALUE_LEN] = "";
    size_t o = 0;
    for (int i = 0; i < n; i++) {
        if (!strcmp(items[i], "-snapshot")) continue;
        if (!strcmp(items[i], "-vga")) { i++; continue; }
        o += (size_t)snprintf(out + o, sizeof out - o, "%s%s", o ? " " : "", items[i]);
        if (o >= sizeof out) o = sizeof out - 1;
    }
    if (c->vga != X86_VGA_CGA) {
        o += (size_t)snprintf(out + o, sizeof out - o, "%s-vga %s", o ? " " : "", vga_names[c->vga]);
        if (o >= sizeof out) o = sizeof out - 1;
        if (c->phosphor != MDA_PHOSPHOR_GREEN)
            o += (size_t)snprintf(out + o, sizeof out - o, ",phosphor=%s", phosphor_names[c->phosphor]);
        if (o >= sizeof out) o = sizeof out - 1;
    }
    if (c->snapshot) snprintf(out + o, sizeof out - o, "%s-snapshot", o ? " " : "");
    wii_ini_set(ini, "machine", "extra", out);

    wii_ini_set(ini, "media", "fda", c->floppies >= 1 ? c->fda : NULL);
    wii_ini_set(ini, "media", "fdb", c->floppies >= 2 ? c->fdb : NULL);
    wii_ini_set(ini, "media", "hda", c->hda);
    wii_ini_set(ini, "media", "hdb", c->hda[0] ? c->hdb : NULL);
    snprintf(v, sizeof v, "%d", c->floppies);
    wii_ini_set(ini, "features", "floppies", c->floppies ? v : NULL);
}

/* ── Run ───────────────────────────────────────────────────────────────────── */

extern const WiiMachine ibm5150_wii_machine;

static bool add_disk(GemuDriveInterface iface, int index, const char *path)
{
    if (!gemu_drive_add_legacy(iface, index, GEMU_DRIVE_MEDIA_DISK, path)) {
        wii_set_error("Can't open %s", path);
        return false;
    }
    return true;
}

/* Run c; features: more -M settings ("" none) besides floppies. */
static WiiExit start(const Settings *c, const char *features)
{
    static RomScan sc;
    memset(&sc, 0, sizeof sc);
    find_roms(&sc);
    if (!sc.have_bios) {
        wii_set_error("No IBM 5150 BIOS found: put it in gemu/ibm5150/roms/ "
                      "(e.g. BIOS_IBM5150_27OCT82_1501476_U33.bin)");
        return WII_EXIT_TO_MENU;
    }

    /* the disks as they are here (a desktop machine's paths: by file name) */
    static char disk[4][256];
    const char *const want[4] = { c->floppies >= 1 ? c->fda : "", c->floppies >= 2 ? c->fdb : "",
                                  c->hda, c->hda[0] ? c->hdb : "" };
    bool embedded = false;
    for (int i = 0; i < 4; i++) {
        disk[i][0] = '\0';
        if (!want[i][0]) continue;
        if (!wii_saved_find_file(&ibm5150_wii_machine, want[i], disk[i], sizeof disk[i])) {
            wii_set_error("Can't find %s", want[i]);
            return WII_EXIT_TO_MENU;
        }
        if (!strncmp(disk[i], "embed:", 6)) embedded = true;
    }

    static char opts[256];
    snprintf(opts, sizeof opts, "floppies=%d%s%s", c->floppies, features[0] ? "," : "", features);
    static char vga_opts[32];
    snprintf(vga_opts, sizeof vga_opts, "phosphor=%s", phosphor_names[c->phosphor]);
    X86Config cfg = {
        .machine = X86_MACHINE_IBM5150, .cpu = cpu_types[c->cpu], .vga = (X86VgaType)c->vga,
        .vga_opts = x86_vga_mono((X86VgaType)c->vga) ? vga_opts : NULL,
        .ram_size = ram_kb[c->ram] << 10, .mouse_com = c->mouse, .machine_opts = opts,
        .display_type = GEMU_DISPLAY_SDL, .display_scale = 1,
    };
    bool have_hdc_rom = false;
    for (int i = 0; i < sc.n; i++) {
        cfg.roms[cfg.n_roms++] = (X86RomLoad){ sc.path[i], sc.region[i] };
        if (strncmp(sc.region[i], "fixed-disk-", 11) == 0) have_hdc_rom = true;
    }
    if (disk[2][0]) {
        if (!have_hdc_rom) {
            wii_set_error("A fixed disk needs the IBM Fixed Disk Adapter ROM "
                          "(5000059_reduced_for_2732_or_27C32.bin) in gemu/ibm5150/roms/");
            return WII_EXIT_TO_MENU;
        }
        cfg.hdc = X86_HDC_IBM;
    }

    gemu_drive_reset_all();
    /* Snapshot - and the GameCube's embedded disks, which are read-only:
     * writes stay in memory. */
    if (c->snapshot || embedded) gemu_drive_snapshot_all();
    if ((disk[0][0] && !add_disk(GEMU_DRIVE_IF_FLOPPY, 0, disk[0])) ||
        (disk[1][0] && !add_disk(GEMU_DRIVE_IF_FLOPPY, 1, disk[1])) ||
        (disk[2][0] && !add_disk(GEMU_DRIVE_IF_IDE, 0, disk[2])) ||
        (disk[3][0] && !add_disk(GEMU_DRIVE_IF_IDE, 1, disk[3]))) {
        gemu_drive_reset_all();
        return WII_EXIT_TO_MENU;
    }

    gemu_display_wii_set_machine(&ibm5150_wii_machine);
    Ibm5150State *s = ibm5150_create(&cfg);
    if (!s) {
        wii_set_error("The IBM 5150 couldn't start (its log says why)");
        gemu_drive_reset_all();
        return WII_EXIT_TO_MENU;
    }
    ibm5150_run(s, &cfg);
    ibm5150_destroy(s);
    gemu_drive_reset_all();
    WiiExit why = wii_take_exit();
    return why == WII_EXIT_NONE ? WII_EXIT_TO_MENU : why;
}

/* A disk from the list (NULL: none): the defaults, the disk in A: or C:. */
static WiiExit ibm5150_wii_run(const char *path)
{
    Settings c;
    defaults(&c);
    if (path) {
        struct stat st;
        if (stat(path, &st) != 0) {
            wii_set_error("Can't open %s", path);
            return WII_EXIT_TO_MENU;
        }
        snprintf((uint64_t)st.st_size <= FLOPPY_MAX ? c.fda : c.hda, sizeof c.fda, "%s", path);
    }
    return start(&c, "");
}

/* A saved machine: its settings, and the file's other -M ones. */
static WiiExit run_saved(const void *p, const WiiIni *ini)
{
    char features[256] = "";
    size_t o = 0;
    for (int i = 0; ; i++) {
        const char *key = wii_ini_key_at(ini, "features", i);
        if (!key) break;
        char v[64];
        if (!strcmp(key, "floppies") || !wii_ini_get(ini, "features", key, v, sizeof v)) continue;
        o += (size_t)snprintf(features + o, sizeof features - o, "%s%s=%s", o ? "," : "", key, v);
        if (o >= sizeof features) { o = sizeof features - 1; break; }
    }
    return start(p, features);
}

static const WiiMachineConfig ibm5150_config = {
    .type = "ibm5150", .size = sizeof(Settings),
    .defaults = defaults, .from_ini = from_ini, .to_ini = to_ini,
    .fields = fields, .n_fields = (int)(sizeof fields / sizeof fields[0]),
    .run = run_saved,
};

const WiiMachine ibm5150_wii_machine = {
    .name          = "ibm5150",
    .description   = "IBM PC 5150",
    .extensions    = ibm5150_extensions,
    .builtin_label = "* No disk (Cassette BASIC) *",
    .run           = ibm5150_wii_run,
    .config        = &ibm5150_config,
};
