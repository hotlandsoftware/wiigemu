/*
 * IBM 5150 bit-exactness test (host build; `make test-x86`).
 *
 * Built twice, from upstream GEMU's sources (GEMU=..., a checkout from
 * before the speed-ups being checked) and from this repository's, linked
 * with this file in place of the front end: a display that types a
 * fixed script (Enter at DOS's date and time prompts, DIR, a mouse moving
 * and clicking) and records every frame, an audio output that records
 * every sample, and a monitor that quits after the last frame.  Each frame
 * also hashes RAM and the CPU's registers, so a difference shows up in the
 * frame it happens, not only once it reaches the screen.
 *
 *   x86_exact BIOS BASIC|- HDCROM|- FLOPPY|- HDD|- FRAMES OUT
 *       -> OUT.frames (u64 per frame), OUT.audio (float)
 *
 * tools/a26_compare.py checks the two runs match.
 */
#include "ibm5150.h"
#include "gemu/monitor.h"
#include "gemu/gemu_display.h"
#include "gemu/audio_out.h"
#include "gemu/drive.h"
#include "gemu/screendump.h"
#include "gemu/util.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *frames_out, *audio_out;
static unsigned frame, frame_limit;
static Ibm5150State *machine;

static uint64_t fnv(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 0x100000001B3ull; }
    return h;
}

/* ── Input script, by frame ────────────────────────────────────────────── */

typedef struct { unsigned from, to; const char *key; } KeyEv;
static const KeyEv script[] = {
    { 1500, 1504, "Return" }, { 1700, 1704, "Return" },        /* date, time */
    { 1900, 1903, "D" }, { 1910, 1913, "I" }, { 1920, 1923, "R" },
    { 1930, 1934, "Return" },
    { 2400, 2402, "Left Shift" }, { 2401, 2402, "8" },         /* "*" */
    { 2500, 2504, "Escape" },
};

/* ── Display ─────────────────────────────────────────────────────────────── */

static int dummy_display;
bool gemu_display_wanted(GemuDisplayType t) { return t != GEMU_DISPLAY_NONE; }
GemuDisplay *gemu_display_create(GemuDisplayType t, const GemuDisplayConfig *c)
{ (void)t; (void)c; return (GemuDisplay *)&dummy_display; }
void gemu_display_destroy(GemuDisplay *d) { (void)d; }
uint32_t gemu_display_poll(GemuDisplay *d) { (void)d; return 0; }
bool gemu_display_is_key_held(GemuDisplay *d, const char *name)
{
    (void)d;
    for (size_t i = 0; i < sizeof script / sizeof *script; i++)
        if (frame >= script[i].from && frame < script[i].to && strcmp(script[i].key, name) == 0)
            return true;
    return false;
}
GemuPointerState gemu_display_get_pointer(const GemuDisplay *d)
{
    (void)d;
    GemuPointerState p = { .x = -1, .y = -1 };
    if (frame >= 2000 && frame < 2100) { p.rel_x = (int)(frame % 7) - 3; p.rel_y = (int)(frame % 5) - 2; }
    if (frame >= 2150 && frame < 2160) { p.button = true; p.pressed = frame == 2150; }
    return p;
}
int  gemu_display_head(const GemuDisplay *d) { (void)d; return 0; }
bool gemu_display_head_shown(const GemuDisplay *d, int head) { (void)d; return head == 0; }
void gemu_display_set_heads(GemuDisplay *d, const GemuDisplayHead *h, int n) { (void)d; (void)h; (void)n; }
bool gemu_display_should_quit(const GemuDisplay *d) { (void)d; return frame >= frame_limit; }
bool gemu_display_reset_requested(const GemuDisplay *d) { (void)d; return false; }
void gemu_display_clear_flags(GemuDisplay *d) { (void)d; }

/* The picture on screen, as ARGB: what the last render sent.  A machine
 * drawing palette indices sends a frame only when its picture changed, so
 * the screen keeps the last one meanwhile (and if it missed a change, the
 * hashes show it). */
static uint32_t *shown;
static int shown_w, shown_h;

static uint32_t *shown_size(int w, int h)
{
    if ((size_t)w * h > (size_t)shown_w * shown_h) shown = realloc(shown, (size_t)w * h * sizeof *shown);
    shown_w = w; shown_h = h;
    return shown;
}

void gemu_display_render_head(GemuDisplay *d, int head, const uint32_t *argb, int w, int h)
{
    (void)d;
    if (head == 0) memcpy(shown_size(w, h), argb, (size_t)w * h * sizeof *argb);
}

bool gemu_display_can_render_indexed(const GemuDisplay *d) { (void)d; return true; }
void gemu_display_render_indexed(GemuDisplay *d, const uint8_t *px, const uint32_t *pal,
                                 unsigned mask, int w, int h)
{
    (void)d;
    uint32_t *o = shown_size(w, h);
    for (size_t i = 0; i < (size_t)w * h; i++) o[i] = pal[px[i] & mask];
}

/* Once per frame, after the machine presented it: the picture, RAM and
 * the CPU. */
void gemu_display_set_paused(GemuDisplay *d, bool p)
{
    (void)d; (void)p;
    if (frame >= frame_limit) return;
    uint64_t hash = 0xCBF29CE484222325ull;
    if (shown) hash = fnv(hash, shown, (size_t)shown_w * shown_h * sizeof *shown);
    hash = fnv(hash, machine->ram, machine->ram_size);
    const X86Cpu *c = &machine->cpu;
    uint16_t regs[] = { c->ax.x, c->bx.x, c->cx.x, c->dx.x, c->si, c->di, c->bp, c->sp,
                        c->cs, c->ds, c->es, c->ss, c->ip, c->flags };
    hash = fnv(hash, regs, sizeof regs);
    fwrite(&hash, sizeof hash, 1, frames_out);
    frame++;
    /* X86_EXACT_SHOT=FILE.ppm: the last frame, to see what the script reached */
    const char *shot = getenv("X86_EXACT_SHOT");
    FILE *f;
    if (shot && shown && frame == frame_limit && (f = fopen(shot, "wb"))) {
        fprintf(f, "P6\n%d %d\n255\n", shown_w, shown_h);
        for (int i = 0; i < shown_w * shown_h; i++) {
            uint8_t rgb[3] = { (uint8_t)(shown[i] >> 16), (uint8_t)(shown[i] >> 8), (uint8_t)shown[i] };
            fwrite(rgb, 1, 3, f);
        }
        fclose(f);
    }
}

/* ── Audio ───────────────────────────────────────────────────────────────── */

struct GemuAudioOut { int unused; };
static GemuAudioOut audio_dev;
GemuAudioOut *gemu_audio_open(const char *who, int rate) { (void)who; (void)rate; return &audio_dev; }
GemuAudioOut *gemu_audio_open_channels(const char *who, int rate, unsigned ch)
{ (void)ch; return gemu_audio_open(who, rate); }
void gemu_audio_close(GemuAudioOut *a) { (void)a; }
void gemu_audio_flush(GemuAudioOut *a) { (void)a; }
void gemu_audio_queue(GemuAudioOut *a, const float *x, size_t n)
{ (void)a; fwrite(x, sizeof(float), n, audio_out); }
uint32_t gemu_audio_queued(const GemuAudioOut *a) { (void)a; return 0; }
uint32_t gemu_audio_underruns(const GemuAudioOut *a) { (void)a; return 0; }

/* ── Monitor (none), util ─────────────────────────────────────────────────── */

struct GemuMonitor { int unused; };
GemuMonitor *gemu_monitor_create(void) { return calloc(1, sizeof(GemuMonitor)); }
void gemu_monitor_destroy(GemuMonitor *m) { free(m); }
void gemu_monitor_start(GemuMonitor *m) { (void)m; }
void gemu_monitor_stop(GemuMonitor *m) { (void)m; }
GemuMonCmd gemu_monitor_poll(GemuMonitor *m) { (void)m; return GEMU_MON_NONE; }
bool gemu_monitor_is_paused(const GemuMonitor *m) { (void)m; return false; }
uint32_t gemu_monitor_step_count(const GemuMonitor *m) { (void)m; return 0; }
void gemu_monitor_shutdown_or_pause(GemuMonitor *m, bool b) { (void)m; (void)b; }
void gemu_monitor_printf(const GemuMonitor *m, const char *f, ...) { (void)m; (void)f; }
bool gemu_monitor_bind(GemuMonitor *m, const char *n, GemuMonHandler f, void *u)
{ (void)m; (void)n; (void)f; (void)u; return true; }
void gemu_monitor_set_memory(GemuMonitor *m, const GemuMonMemory *x) { (void)m; (void)x; }
void gemu_monitor_set_cpu_state_cb(GemuMonitor *m, void (*cb)(void *, char *, size_t), void *u)
{ (void)m; (void)cb; (void)u; }
void gemu_monitor_set_screendump_cb(GemuMonitor *m, bool (*cb)(void *, const char *), void *u)
{ (void)m; (void)cb; (void)u; }
void gemu_monitor_attach_machine(GemuMonitor *m, GemuMachine *x, const char *d)
{ (void)m; (void)x; (void)d; }
bool gemu_monitor_check_exec(GemuMonitor *m, uint32_t a) { (void)m; (void)a; return false; }
bool gemu_monitor_has_exec_breakpoints(const GemuMonitor *m) { (void)m; return false; }
bool gemu_monitor_register_media(GemuMonitor *m, const GemuMediaDevice *d) { (void)m; (void)d; return true; }
GemuMediaDevice *gemu_monitor_find_media(GemuMonitor *m, const char *n) { (void)m; (void)n; return NULL; }
bool gemu_screendump_argb(const char *p, const uint32_t *a, int w, int h)
{ (void)p; (void)a; (void)w; (void)h; return false; }
void gemu_sleep_ms(unsigned ms) { (void)ms; }
void gemu_config_path(char *o, size_t l, const char *f) { snprintf(o, l, "%s", f); }
void gemu_ensure_parent_dir(const char *p) { (void)p; }

/* ── Main ────────────────────────────────────────────────────────────────── */

int main(int argc, char **argv)
{
    if (argc != 8) {
        fprintf(stderr, "usage: x86_exact BIOS BASIC|- HDCROM|- FLOPPY|- HDD|- FRAMES OUT\n");
        return 2;
    }
    frame_limit = (unsigned)atoi(argv[6]);
    char path[1024];
    snprintf(path, sizeof path, "%s.frames", argv[7]); frames_out = fopen(path, "wb");
    snprintf(path, sizeof path, "%s.audio", argv[7]);  audio_out = fopen(path, "wb");
    if (!frames_out || !audio_out) { perror(argv[7]); return 1; }

    X86Config cfg = {
        .machine = X86_MACHINE_IBM5150, .cpu = X86_CPU_8088, .vga = X86_VGA_CGA,
        .ram_size = 256u << 10, .mouse_com = 1, .machine_opts = "floppies=2",
        .display_type = GEMU_DISPLAY_SDL,
    };
    /* X86_EXACT_VGA=mda|hercules: that card instead of the CGA */
    const char *vga = getenv("X86_EXACT_VGA");
    if (vga && !strcmp(vga, "mda")) cfg.vga = X86_VGA_MDA;
    if (vga && !strcmp(vga, "hercules")) cfg.vga = X86_VGA_HERCULES;
    cfg.roms[cfg.n_roms++] = (X86RomLoad){ argv[1], "bios" };
    if (strcmp(argv[2], "-")) cfg.roms[cfg.n_roms++] = (X86RomLoad){ argv[2], "basic" };
    if (strcmp(argv[3], "-")) cfg.roms[cfg.n_roms++] = (X86RomLoad){ argv[3], "fixed-disk-5000059" };
    /* snapshot: the disks' writes stay in memory, so both runs see the same images */
    gemu_drive_snapshot_all();
    if (strcmp(argv[4], "-") &&
        !gemu_drive_add_legacy(GEMU_DRIVE_IF_FLOPPY, 0, GEMU_DRIVE_MEDIA_DISK, argv[4])) return 1;
    if (strcmp(argv[5], "-")) {
        cfg.hdc = X86_HDC_IBM;
        if (!gemu_drive_add_legacy(GEMU_DRIVE_IF_IDE, 0, GEMU_DRIVE_MEDIA_DISK, argv[5])) return 1;
    }
    machine = ibm5150_create(&cfg);
    if (!machine) return 1;
    ibm5150_run(machine, &cfg);
    ibm5150_destroy(machine);
    fclose(frames_out);
    fclose(audio_out);
    return 0;
}
