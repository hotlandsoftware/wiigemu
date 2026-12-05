/*
 * x86 family setup for the Wii: the IBM 5150.
 *
 * Upstream src/x86_setup.c turns the command line into an X86Config; here
 * the ROM browser supplies the disk and the rest is fixed:
 *
 *   ROMs     found by SHA-256 (upstream's romdb, as -rom DIR) in the
 *            machine's folder's roms/, then the folder itself: the BIOS
 *            (the newest found - the fixed disk needs 10/27/82 or later),
 *            Cassette BASIC, the fixed disk adapter's ROM
 *   disk     the chosen image: a diskette's size goes in drive A:, a bigger
 *            one is the fixed disk C: (adding IBM's adapter); the built-in
 *            entry boots with no disk, into Cassette BASIC.  Drive B: is
 *            there and empty.  HOME > Drives changes diskettes.
 *   the rest CGA, 256K (POST's memory test takes longer the more there
 *            is), a Microsoft serial mouse on COM1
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
#include "gemu/sha256.h"
#include "gemu/wii.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define IBM5150_RAM (256u << 10)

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

/* ── Run ───────────────────────────────────────────────────────────────────── */

extern const WiiMachine ibm5150_wii_machine;

static WiiExit ibm5150_wii_run(const char *disk)
{
    static RomScan sc;
    memset(&sc, 0, sizeof sc);
    find_roms(&sc);
    if (!sc.have_bios) {
        wii_set_error("No IBM 5150 BIOS found: put it in gemu/ibm5150/roms/ "
                      "(e.g. BIOS_IBM5150_27OCT82_1501476_U33.bin)");
        return WII_EXIT_TO_MENU;
    }

    X86Config cfg = {
        .machine = X86_MACHINE_IBM5150, .cpu = X86_CPU_8088, .vga = X86_VGA_CGA,
        .ram_size = IBM5150_RAM, .mouse_com = 1, .machine_opts = "floppies=2",
        .display_type = GEMU_DISPLAY_SDL, .display_scale = 1,
    };
    bool have_hdc_rom = false;
    for (int i = 0; i < sc.n; i++) {
        cfg.roms[cfg.n_roms++] = (X86RomLoad){ sc.path[i], sc.region[i] };
        if (strncmp(sc.region[i], "fixed-disk-", 11) == 0) have_hdc_rom = true;
    }

    gemu_drive_reset_all();
    /* The GameCube's embedded disks are read-only: writes stay in memory. */
    if (disk && strncmp(disk, "embed:", 6) == 0) gemu_drive_snapshot_all();
    if (disk) {
        struct stat st;
        if (stat(disk, &st) != 0) {
            wii_set_error("Can't open %s", disk);
            return WII_EXIT_TO_MENU;
        }
        bool floppy = (uint64_t)st.st_size <= FLOPPY_MAX;
        if (!floppy && !have_hdc_rom) {
            wii_set_error("A fixed disk needs the IBM Fixed Disk Adapter ROM "
                          "(5000059_reduced_for_2732_or_27C32.bin) in gemu/ibm5150/roms/");
            return WII_EXIT_TO_MENU;
        }
        if (!floppy) cfg.hdc = X86_HDC_IBM;
        if (!gemu_drive_add_legacy(floppy ? GEMU_DRIVE_IF_FLOPPY : GEMU_DRIVE_IF_IDE, 0,
                                   GEMU_DRIVE_MEDIA_DISK, disk)) {
            wii_set_error("Can't open %s", disk);
            gemu_drive_reset_all();
            return WII_EXIT_TO_MENU;
        }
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

const WiiMachine ibm5150_wii_machine = {
    .name          = "ibm5150",
    .description   = "IBM PC 5150",
    .title         = "IBM PC 5150 - disks",
    .extensions    = ibm5150_extensions,
    .builtin_label = "* No disk (Cassette BASIC) *",
    .run           = ibm5150_wii_run,
};
