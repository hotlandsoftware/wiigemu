/*
 * Upstream's display front end (gemu/gemu_display.h) on the Wii, for
 * machines that run upstream's own run loop - the IBM 5150's
 * ibm5150_run() polls this exactly as it polls desktop GEMU's SDL window.
 *
 *   picture    each frame's ARGB bitmap, scaled to fill the 4:3 TV, through
 *              the canvas (its colours go in the machine half of the
 *              palette - CGA and MDA pictures have a handful)
 *   keyboard   gemu_display_is_key_held() by upstream's key names, from a
 *              USB keyboard (Wii; Dolphin can emulate one), the controllers
 *              (D-pad arrows, 2/A Enter, 1/B Esc, ...) and an on-screen PC
 *              keyboard (- / + or GameCube Z)
 *   pointer    the mouse, from the Wii Remote's IR pointer (A left button,
 *              B right), a USB mouse, or the GameCube C stick (R/L); see
 *              pointer_motion()
 *   HOME       the menu bar: Machine (Pause, Reset, ...), Drives (insert
 *              or eject a disk in each drive the machine registered with
 *              its monitor), Input
 *
 * One display at a time, for the machine that's running.
 */
#include "gemu/gemu_display.h"
#include "gemu/display_wii.h"
#include "gemu/monitor.h"
#include "gemu/menubar_wii.h"
#include "gemu/video_wii.h"
#include "gemu/input_wii.h"
#include "gemu/wii.h"

#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#ifdef HW_RVL
#include <wiikeyboard/keyboard.h>
#include <ogc/usbmouse.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Keys, by upstream's names (machine_ibm5150.c's XT_KEYMAP) ───────────── */

enum {
    K_ESC, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_0, K_MINUS, K_EQUALS,
    K_BKSP, K_TAB, K_Q, K_W, K_E, K_R, K_T, K_Y, K_U, K_I, K_O, K_P, K_LBRACK,
    K_RBRACK, K_RETURN, K_LCTRL, K_RCTRL, K_A, K_S, K_D, K_F, K_G, K_H, K_J, K_K,
    K_L, K_SEMI, K_QUOTE, K_GRAVE, K_LSHIFT, K_BSLASH, K_Z, K_X, K_C, K_V, K_B,
    K_N, K_M, K_COMMA, K_PERIOD, K_SLASH, K_RSHIFT, K_KPMUL, K_LALT, K_RALT,
    K_SPACE, K_CAPS, K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10,
    K_NUMLOCK, K_SCROLL, K_HOME, K_UP, K_PGUP, K_KPMINUS, K_LEFT, K_KP5, K_RIGHT,
    K_KPPLUS, K_END, K_DOWN, K_PGDN, K_INS, K_DEL,
    K_COUNT, K_NONE = 0xFF
};

static const char *const key_names[K_COUNT] = {
    "Escape", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=",
    "Backspace", "Tab", "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "[",
    "]", "Return", "Left Ctrl", "Right Ctrl", "A", "S", "D", "F", "G", "H", "J", "K",
    "L", ";", "'", "`", "Left Shift", "\\", "Z", "X", "C", "V", "B",
    "N", "M", ",", ".", "/", "Right Shift", "Keypad *", "Left Alt", "Right Alt",
    "Space", "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10",
    "Numlock", "ScrollLock", "Home", "Up", "PageUp", "Keypad -", "Left", "Keypad 5", "Right",
    "Keypad +", "End", "Down", "PageDown", "Insert", "Delete",
};

#ifdef HW_RVL
/* USB HID keyboard usage -> key (US layout; the 5150 has no F11/F12). */
static uint8_t hid_key(uint8_t u)
{
    if (u >= 0x04 && u <= 0x1D) {               /* A-Z */
        static const uint8_t letters[26] = {
            K_A, K_B, K_C, K_D, K_E, K_F, K_G, K_H, K_I, K_J, K_K, K_L, K_M,
            K_N, K_O, K_P, K_Q, K_R, K_S, K_T, K_U, K_V, K_W, K_X, K_Y, K_Z };
        return letters[u - 0x04];
    }
    if (u >= 0x1E && u <= 0x27) return (uint8_t)(K_1 + (u - 0x1E));   /* 1-9, 0 */
    if (u >= 0x3A && u <= 0x43) return (uint8_t)(K_F1 + (u - 0x3A));  /* F1-F10 */
    switch (u) {
    case 0x28: case 0x58: return K_RETURN;
    case 0x29: return K_ESC;     case 0x2A: return K_BKSP;   case 0x2B: return K_TAB;
    case 0x2C: return K_SPACE;   case 0x2D: return K_MINUS;  case 0x2E: return K_EQUALS;
    case 0x2F: return K_LBRACK;  case 0x30: return K_RBRACK;
    case 0x31: case 0x32: case 0x64: return K_BSLASH;
    case 0x33: return K_SEMI;    case 0x34: return K_QUOTE;  case 0x35: return K_GRAVE;
    case 0x36: return K_COMMA;   case 0x37: return K_PERIOD;
    case 0x38: case 0x54: return K_SLASH;
    case 0x39: return K_CAPS;    case 0x46: case 0x55: return K_KPMUL;   /* PrtSc is Shift+* */
    case 0x47: return K_SCROLL;  case 0x53: return K_NUMLOCK;
    case 0x49: case 0x62: return K_INS;   case 0x4C: case 0x63: return K_DEL;
    case 0x4A: case 0x5F: return K_HOME;  case 0x4D: case 0x59: return K_END;
    case 0x4B: case 0x61: return K_PGUP;  case 0x4E: case 0x5B: return K_PGDN;
    case 0x4F: case 0x5E: return K_RIGHT; case 0x50: case 0x5C: return K_LEFT;
    case 0x51: case 0x5A: return K_DOWN;  case 0x52: case 0x60: return K_UP;
    case 0x56: return K_KPMINUS; case 0x57: return K_KPPLUS; case 0x5D: return K_KP5;
    case 0xE0: return K_LCTRL;   case 0xE1: return K_LSHIFT; case 0xE2: return K_LALT;
    case 0xE4: return K_RCTRL;   case 0xE5: return K_RSHIFT; case 0xE6: return K_RALT;
    default: return K_NONE;
    }
}
#endif

/* ── On-screen keyboard: the 83-key PC keyboard's layout ─────────────────── */

typedef struct { const char *label; uint8_t key; uint8_t w; } OskKey;   /* w: half keys */
#define GAP(w) { NULL, K_NONE, w }
#define OSK_ROWS 5

static const OskKey osk_row0[] = {
    {"F1",K_F1,2},{"F2",K_F2,2},GAP(1),{"Esc",K_ESC,2},{"1",K_1,2},{"2",K_2,2},{"3",K_3,2},
    {"4",K_4,2},{"5",K_5,2},{"6",K_6,2},{"7",K_7,2},{"8",K_8,2},{"9",K_9,2},{"0",K_0,2},
    {"-",K_MINUS,2},{"=",K_EQUALS,2},{"Bksp",K_BKSP,4},GAP(1),{"NumLk",K_NUMLOCK,4},
    {"ScrLk",K_SCROLL,4} };
static const OskKey osk_row1[] = {
    {"F3",K_F3,2},{"F4",K_F4,2},GAP(1),{"Tab",K_TAB,3},{"Q",K_Q,2},{"W",K_W,2},{"E",K_E,2},
    {"R",K_R,2},{"T",K_T,2},{"Y",K_Y,2},{"U",K_U,2},{"I",K_I,2},{"O",K_O,2},{"P",K_P,2},
    {"[",K_LBRACK,2},{"]",K_RBRACK,2},{"Enter",K_RETURN,3},GAP(1),{"7",K_HOME,2},
    {"8",K_UP,2},{"9",K_PGUP,2},{"-",K_KPMINUS,2} };
static const OskKey osk_row2[] = {
    {"F5",K_F5,2},{"F6",K_F6,2},GAP(1),{"Ctrl",K_LCTRL,3},{"A",K_A,2},{"S",K_S,2},{"D",K_D,2},
    {"F",K_F,2},{"G",K_G,2},{"H",K_H,2},{"J",K_J,2},{"K",K_K,2},{"L",K_L,2},{";",K_SEMI,2},
    {"'",K_QUOTE,2},{"`",K_GRAVE,2},GAP(3),GAP(1),{"4",K_LEFT,2},{"5",K_KP5,2},
    {"6",K_RIGHT,2},{"+",K_KPPLUS,2} };
static const OskKey osk_row3[] = {
    {"F7",K_F7,2},{"F8",K_F8,2},GAP(1),{"Shift",K_LSHIFT,3},{"\\",K_BSLASH,2},{"Z",K_Z,2},
    {"X",K_X,2},{"C",K_C,2},{"V",K_V,2},{"B",K_B,2},{"N",K_N,2},{"M",K_M,2},{",",K_COMMA,2},
    {".",K_PERIOD,2},{"/",K_SLASH,2},{"Shift",K_RSHIFT,3},{"*",K_KPMUL,2},GAP(1),
    {"1",K_END,2},{"2",K_DOWN,2},{"3",K_PGDN,2},GAP(2) };
static const OskKey osk_row4[] = {
    {"F9",K_F9,2},{"F10",K_F10,2},GAP(1),{"Alt",K_LALT,3},{"Space",K_SPACE,20},
    {"Caps",K_CAPS,4},GAP(3),GAP(1),{"0",K_INS,4},{".",K_DEL,2},GAP(2) };

static const struct { const OskKey *k; int n; } osk_rows[OSK_ROWS] = {
    { osk_row0, (int)(sizeof osk_row0 / sizeof *osk_row0) },
    { osk_row1, (int)(sizeof osk_row1 / sizeof *osk_row1) },
    { osk_row2, (int)(sizeof osk_row2 / sizeof *osk_row2) },
    { osk_row3, (int)(sizeof osk_row3 / sizeof *osk_row3) },
    { osk_row4, (int)(sizeof osk_row4 / sizeof *osk_row4) },
};

#define OSK_HALF     14      /* pixels per half key */
#define OSK_KEY_H    24
#define OSK_ROW_H    27
#define OSK_TOP      6       /* inside the keyboard area */
#define OSK_H        (OSK_TOP + OSK_ROWS * OSK_ROW_H + 16)
#define OSK_WIDTH    (44 * OSK_HALF)

/* A typed key is held this many polls (one frame each), so the machine's
 * keyboard scan sees it go down and come up again. */
#define OSK_HOLD     3

/* ── The display ──────────────────────────────────────────────────────────── */

struct GemuDisplay {
    GemuMonitor *mon;
    WiiMenubar  *menubar;
    int          n_heads;
    bool         quit, reset, paused;

    /* keyboard: each source's view, OR'd */
    bool         usb_held[K_COUNT];
    bool         pad_held[K_COUNT];
    bool         osk_held[K_COUNT];

    /* on-screen keyboard */
    bool         osk_on;
    int          osk_row, osk_col;
    bool         osk_latched[K_COUNT];   /* Shift/Ctrl/Alt, until the next key */
    uint8_t      osk_typing;             /* key being typed, or K_NONE */
    int          osk_timer;

    /* pointer */
    bool         ir_mouse;               /* Input > Wii Remote pointer is the mouse */
    bool         ir_was_on;
    int          ir_x, ir_y;             /* where it pointed at the last poll */
    int          frac_x, frac_y;         /* motion not yet a whole picture pixel */
    GemuPointerState ptr;

    /* the last frame, for redraws under the menu bar: ARGB (last), or
     * palette indices (last_px: pixel i is last_pal[last_px[i] & last_mask],
     * from gemu_display_render_indexed) */
    const uint32_t *last;
    const uint8_t  *last_px;
    const uint32_t *last_pal;
    unsigned     last_mask;
    int          last_w, last_h;

    /* A machine drawing indexed frames sends one only when its picture
     * changed, so what's over the picture is redrawn at the next poll
     * when that changed instead (redraw_if_needed). */
    bool         presented;              /* a frame went up since the last poll */
    bool         overlay_shown;          /* the last one had the keyboard or "CPU halted" on it */
    bool         dirty;                  /* the screen isn't the picture (the menu bar was up) */
#ifdef GEMU_WII_AUTOTEST
    u64          last_poll;
    uint32_t     slept_at_poll, draw_us, present_us, presents;
#endif
};

static const WiiMachine *cur_machine;
static GemuDisplay *cur_display;          /* for menu callbacks */

void gemu_display_wii_set_machine(const WiiMachine *m) { cur_machine = m; }

bool gemu_display_wanted(GemuDisplayType t) { return t != GEMU_DISPLAY_NONE; }

/* ── Picture ──────────────────────────────────────────────────────────────── */

static uint32_t pal_rgb[128];
static int      pal_n;

/* Pixel pair (two ARGB, the left one high) -> its YUYV word, for the
 * direct path: text alternates between a few pairs.  Emptied whenever a
 * palette slot gets another colour. */
#define PAIR_CACHE 64
static uint64_t pair_key[PAIR_CACHE];
static uint32_t pair_word[PAIR_CACHE];
static void pair_cache_clear(void) { memset(pair_key, 0xFF, sizeof pair_key); }

static uint8_t pal_index(uint32_t argb)
{
    uint32_t rgb = argb & 0xFFFFFFu;
    for (int i = 0; i < pal_n; i++)
        if (pal_rgb[i] == rgb) return (uint8_t)(WII_COL_MACHINE + i);
    if (pal_n == 128) {                     /* more colours than slots: start over */
        pal_n = 0;
        pair_cache_clear();
    }
    pal_rgb[pal_n] = rgb;
    wii_video_set_color(WII_COL_MACHINE + pal_n, rgb);
    return (uint8_t)(WII_COL_MACHINE + pal_n++);
}

static uint32_t pair_yuyv(uint64_t pr)
{
    unsigned h = (unsigned)((pr ^ (pr >> 23) ^ (pr >> 41)) & (PAIR_CACHE - 1));
    if (pair_key[h] != pr) {
        pair_word[h] = wii_video_yuyv(pal_index((uint32_t)(pr >> 32)), pal_index((uint32_t)pr));
        pair_key[h] = pr;
    }
    return pair_word[h];
}

/* The picture scaled into canvas rows [0, out_h): whole width, the 4:3 TV
 * being the monitor's shape too. */
static void draw_picture(const uint32_t *argb, int w, int h, int out_h)
{
    int cw = wii_video_width();
    uint8_t *canvas = wii_video_canvas();
    static int xmap[1024], xmap_w = -1, xmap_cw = -1;
    if (xmap_w != w || xmap_cw != cw) {
        for (int x = 0; x < cw && x < 1024; x++) xmap[x] = x * w / cw;
        xmap_w = w; xmap_cw = cw;
    }
    int last_sy = -1;
    uint8_t *prev = NULL;
    for (int y = 0; y < out_h; y++) {
        uint8_t *row = canvas + (size_t)y * cw;
        int sy = y * h / out_h;
        if (sy == last_sy && prev) { memcpy(row, prev, (size_t)cw); continue; }
        const uint32_t *src = argb + (size_t)sy * w;
        uint32_t lc = ~0u; uint8_t li = 0;
        for (int x = 0; x < cw; x++) {
            uint32_t c = src[xmap[x]];
            if (c != lc) { lc = c; li = pal_index(c); }
            row[x] = li;
        }
        last_sy = sy; prev = row;
    }
}

/* The same, straight into the next framebuffer as YUYV (two pixels a word),
 * skipping the canvas and its conversion: for frames with nothing over the
 * picture.  Rows the scaling repeats are copied. */
static void draw_picture_direct(const uint32_t *argb, int w, int h, int out_h)
{
    int cw = wii_video_width(), wpr = cw / 2;
    uint32_t *fb = wii_video_direct();
    static int xmap[1024], xmap_w = -1, xmap_cw = -1;
    if (xmap_w != w || xmap_cw != cw) {
        for (int x = 0; x < cw && x < 1024; x++) xmap[x] = x * w / cw;
        xmap_w = w; xmap_cw = cw;
    }
    int last_sy = -1;
    const uint32_t *prev = NULL;
    for (int y = 0; y < out_h; y++) {
        uint32_t *row = fb + (size_t)y * wpr;
        wii_video_claim(row, wpr);
        int sy = y * h / out_h;
        if (sy == last_sy && prev) { memcpy(row, prev, (size_t)wpr * 4); continue; }
        const uint32_t *src = argb + (size_t)sy * w;
        if (w == cw) {                  /* CGA: pixel for pixel, a pair per load */
            const uint64_t *src2 = (const uint64_t *)src;
            uint64_t last = ~0ull;
            uint32_t word = 0;
            for (int i = 0; i < wpr; i++) {
                uint64_t pr = src2[i];
                if (pr != last) {
                    last = pr;
                    word = pair_yuyv(pr);
                }
                row[i] = word;
            }
        } else {
            uint32_t la = ~0u, lb = ~0u, word = 0;
            for (int i = 0; i < wpr; i++) {
                uint32_t a = src[xmap[2 * i]], b = src[xmap[2 * i + 1]];
                if (a != la || b != lb) {
                    la = a; lb = b;
                    word = pair_yuyv((uint64_t)a << 32 | b);
                }
                row[i] = word;
            }
        }
        last_sy = sy; prev = row;
    }
}

/* ── Indexed pictures (gemu_display_render_indexed) ──────────────────────────
 *
 * Up to 16 colours (mask <= 0x0F: the CGA's 16, MDA / Hercules's 4): each
 * pair of pixels is one lookup, ipair[(left << 4) | right], of the YUYV word
 * for those two colours.  The table is made again when the palette changes. */
static uint32_t ipair[256];
static uint32_t ipair_pal[16];
static unsigned ipair_mask = ~0u;

static void ipair_update(const uint32_t *pal, unsigned mask)
{
    unsigned n = mask + 1;
    if (mask == ipair_mask && !memcmp(pal, ipair_pal, n * sizeof *pal)) return;
    uint8_t idx[16];
    for (unsigned i = 0; i < n; i++) idx[i] = pal_index(pal[i]);
    for (unsigned a = 0; a < n; a++)
        for (unsigned b = 0; b < n; b++)
            ipair[a << 4 | b] = wii_video_yuyv(idx[a], idx[b]);
    memcpy(ipair_pal, pal, n * sizeof *pal);
    ipair_mask = mask;
}

/* draw_picture() for an indexed frame: into canvas rows [0, out_h). */
static void draw_indexed(const uint8_t *px, const uint32_t *pal, unsigned mask,
                         int w, int h, int out_h)
{
    int cw = wii_video_width();
    uint8_t *canvas = wii_video_canvas();
    uint8_t idx[16];
    for (unsigned i = 0; i <= mask; i++) idx[i] = pal_index(pal[i]);
    static int xmap[1024], xmap_w = -1, xmap_cw = -1;
    if (xmap_w != w || xmap_cw != cw) {
        for (int x = 0; x < cw && x < 1024; x++) xmap[x] = x * w / cw;
        xmap_w = w; xmap_cw = cw;
    }
    int last_sy = -1;
    uint8_t *prev = NULL;
    for (int y = 0; y < out_h; y++) {
        uint8_t *row = canvas + (size_t)y * cw;
        int sy = y * h / out_h;
        if (sy == last_sy && prev) { memcpy(row, prev, (size_t)cw); continue; }
        const uint8_t *src = px + (size_t)sy * w;
        for (int x = 0; x < cw; x++) row[x] = idx[src[xmap[x]] & mask];
        last_sy = sy; prev = row;
    }
}

/* draw_picture_direct() for an indexed frame. */
static void draw_indexed_direct(const uint8_t *px, unsigned mask, int w, int h, int out_h)
{
    int cw = wii_video_width(), wpr = cw / 2;
    uint32_t *fb = wii_video_direct();
    static int xmap[1024], xmap_w = -1, xmap_cw = -1;
    if (xmap_w != w || xmap_cw != cw) {
        for (int x = 0; x < cw && x < 1024; x++) xmap[x] = x * w / cw;
        xmap_w = w; xmap_cw = cw;
    }
    int last_sy = -1;
    const uint32_t *prev = NULL;
    for (int y = 0; y < out_h; y++) {
        uint32_t *row = fb + (size_t)y * wpr;
        wii_video_claim(row, wpr);
        int sy = y * h / out_h;
        if (sy == last_sy && prev) { memcpy(row, prev, (size_t)wpr * 4); continue; }
        const uint8_t *src = px + (size_t)sy * w;
        if (w == cw) {                  /* CGA: pixel for pixel, four a load */
            uint32_t last = ~0u, w0 = 0, w1 = 0;
            for (int i = 0; i < wpr; i += 2, src += 4) {
                uint32_t q;
                memcpy(&q, src, 4);
                if (q != last) {
                    last = q;
                    w0 = ipair[(src[0] & mask) << 4 | (src[1] & mask)];
                    w1 = ipair[(src[2] & mask) << 4 | (src[3] & mask)];
                }
                row[i] = w0;
                row[i + 1] = w1;
            }
        } else {                        /* MDA / Hercules: 720 wide, scaled */
            for (int i = 0; i < wpr; i++)
                row[i] = ipair[(src[xmap[2 * i]] & mask) << 4 | (src[xmap[2 * i + 1]] & mask)];
        }
        last_sy = sy; prev = row;
    }
}

static int osk_x0(void) { return (wii_video_width() - OSK_WIDTH) / 2; }
static int osk_y0(void) { return wii_video_height() - OSK_H; }

static void key_rect(int r, int i, int *x, int *y, int *w)
{
    int hx = 0;
    for (int j = 0; j < i; j++) hx += osk_rows[r].k[j].w;
    *x = osk_x0() + hx * OSK_HALF;
    *y = osk_y0() + OSK_TOP + r * OSK_ROW_H;
    *w = osk_rows[r].k[i].w * OSK_HALF - 3;
}

static void draw_osk(const GemuDisplay *d)
{
    int y0 = osk_y0();
    wii_video_fill(0, y0, wii_video_width(), OSK_H, WII_COL_DARK);
    for (int r = 0; r < OSK_ROWS; r++)
        for (int i = 0; i < osk_rows[r].n; i++) {
            const OskKey *k = &osk_rows[r].k[i];
            if (!k->label) continue;
            int x, y, w;
            key_rect(r, i, &x, &y, &w);
            bool sel = r == d->osk_row && i == d->osk_col;
            bool down = d->osk_held[k->key] || d->osk_latched[k->key];
            wii_video_fill(x, y, w, OSK_KEY_H, down ? WII_COL_KEY_HELD : WII_COL_KEY);
            if (sel) wii_video_frame(x - 1, y - 1, w + 2, OSK_KEY_H + 2, 2, WII_COL_ACCENT);
            int tw = wii_video_text_width(1, k->label);
            wii_video_text(x + (w - tw) / 2, y + (OSK_KEY_H - 8) / 2, 1,
                           down ? WII_COL_BLACK : WII_COL_WHITE, k->label);
        }
    wii_video_textf(osk_x0(), y0 + OSK_H - 11, 1, WII_COL_GREY,
                    "D-pad/point: choose  2/A: type  1/B: close  %s/%s: hide  %s: menu",
                    WII_KEY_MINUS, WII_KEY_PLUS, WII_KEY_HOME);
}

static void draw_frame(GemuDisplay *d)
{
    int ch = wii_video_height();
    int pic_h = d->osk_on ? ch - OSK_H : ch;
    if (d->last_px) draw_indexed(d->last_px, d->last_pal, d->last_mask, d->last_w, d->last_h, pic_h);
    else if (d->last) draw_picture(d->last, d->last_w, d->last_h, pic_h);
    else wii_video_fill(0, 0, wii_video_width(), pic_h, WII_COL_BLACK);
    if (d->osk_on) draw_osk(d);
    if (d->paused && !gemu_monitor_is_paused(d->mon))
        wii_video_text(8, 8, 1, WII_COL_ERROR, "CPU halted");
}

/* ── Menu bar: Drives, Input ─────────────────────────────────────────────── */

static void mb_reset(void *ud) { ((GemuDisplay *)ud)->reset = true; }
static void mb_draw(void *ud)  { draw_frame(ud); }

/* "floppy0" -> "Floppy A", "ide0-hd0" -> "Fixed disk C" (the 5150's names
 * for them); anything else as it is. */
static void drive_label(const char *name, char *out, size_t n)
{
    if (strncmp(name, "floppy", 6) == 0 && name[6] >= '0' && name[6] <= '3' && !name[7])
        snprintf(out, n, "Floppy %c", 'A' + (name[6] - '0'));
    else if (strncmp(name, "ide0-hd", 7) == 0 && (name[7] == '0' || name[7] == '1') && !name[8])
        snprintf(out, n, "Fixed disk %c", 'C' + (name[7] - '0'));
    else
        snprintf(out, n, "%s", name);
}

static const char *base_name(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

static void drive_insert(void *ud, int idx)
{
    GemuDisplay *d = ud;
    const GemuMediaDevice *dev = gemu_monitor_media_get(d->mon, idx);
    if (!dev || !dev->change || !cur_machine) return;
    WiiMachine pick = *cur_machine;          /* its disk images only: no built-in */
    pick.builtin_label = NULL;               /* entry or saved machines */
    pick.config = NULL;
    const char *path = NULL, *saved = NULL;
    WiiExit why = wii_browser_run(&pick, true, &path, &saved);
    if (why == WII_EXIT_TO_MENU || !path) return;           /* went back: no change */
    if (why != WII_EXIT_NONE) { d->quit = true; wii_request_exit(why); return; }
    char err[256] = "";
    if (dev->change(dev->ud, path, err, sizeof err) != GEMU_MEDIA_OK)
        printf("gemu: %s: %s\n", dev->name, err);
    wii_input_flush();
}

static void drive_eject(void *ud, int idx)
{
    GemuDisplay *d = ud;
    const GemuMediaDevice *dev = gemu_monitor_media_get(d->mon, idx);
    char err[256] = "";
    if (dev && dev->eject && dev->eject(dev->ud, err, sizeof err) != GEMU_MEDIA_OK)
        printf("gemu: %s: %s\n", dev->name, err);
}

static bool drive_has_media(void *ud, int idx)
{
    const GemuMediaDevice *dev = gemu_monitor_media_get(((GemuDisplay *)ud)->mon, idx);
    return dev && dev->file[0];
}

static bool never(void *ud, int arg) { (void)ud; (void)arg; return false; }

static void mb_menus(void *ud, GemuMenu *bar)
{
    GemuDisplay *d = ud;
    int n = gemu_monitor_media_count(d->mon);
    if (n == 0) return;
    GemuMenu *drives = gemu_menu_add_submenu(bar, "Drives");
    for (int i = 0; i < n; i++) {
        const GemuMediaDevice *dev = gemu_monitor_media_get(d->mon, i);
        char name[32], label[96];
        drive_label(dev->name, name, sizeof name);
        snprintf(label, sizeof label, "%s: %.48s", name, dev->file[0] ? base_name(dev->file) : "(empty)");
        if (!dev->change && !dev->eject) {        /* a fixed disk: just what's in it */
            GemuMenuItem *it = gemu_menu_add(drives, GEMU_MENU_ACTION, label, NULL, d, i);
            it->enabled = never;
            continue;
        }
        GemuMenu *m = gemu_menu_add_submenu(drives, label);
        if (dev->change) gemu_menu_add(m, GEMU_MENU_ACTION, "Insert disk...", drive_insert, d, i);
        if (dev->eject) {
            GemuMenuItem *it = gemu_menu_add(m, GEMU_MENU_ACTION, "Eject", drive_eject, d, i);
            it->enabled = drive_has_media;
        }
    }
}

static bool osk_is_on(void *ud, int arg)  { (void)arg; return ((GemuDisplay *)ud)->osk_on; }
static void osk_toggle(void *ud, int arg) { (void)arg; GemuDisplay *d = ud; d->osk_on = !d->osk_on; }
#ifdef HW_RVL
static bool ir_is_on(void *ud, int arg)   { (void)arg; return ((GemuDisplay *)ud)->ir_mouse; }
static void ir_toggle(void *ud, int arg)  { (void)arg; GemuDisplay *d = ud; d->ir_mouse = !d->ir_mouse; }
#endif

static void mb_input_items(void *ud, GemuMenu *input)
{
    GemuMenuItem *it = gemu_menu_add(input, GEMU_MENU_CHECK, "On-screen keyboard", osk_toggle, ud, 0);
    it->checked = osk_is_on;
#ifdef HW_RVL
    it = gemu_menu_add(input, GEMU_MENU_CHECK, "Wii Remote pointer is the mouse", ir_toggle, ud, 0);
    it->checked = ir_is_on;
#endif
}

/* ── Create / destroy ─────────────────────────────────────────────────────── */

GemuDisplay *gemu_display_create(GemuDisplayType type, const GemuDisplayConfig *cfg)
{
    (void)type;
    GemuDisplay *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->mon = cfg->monitor;
    d->n_heads = 1;
    d->ir_mouse = true;
    d->osk_typing = K_NONE;
    d->osk_row = 2; d->osk_col = 4;                 /* "A" */
    d->menubar = wii_menubar_new(&(WiiMenubarHooks){
        .reset = mb_reset, .menus = mb_menus, .input_items = mb_input_items,
        .draw_frame = mb_draw, .ud = d });
#ifdef HW_RVL
    static bool usb_up;
    if (!usb_up) { KEYBOARD_Init(NULL); MOUSE_Init(); usb_up = true; }
    KEYBOARD_FlushEvents();
    MOUSE_FlushEvents();
#endif
    pal_n = 0;
    wii_video_clear(WII_COL_BLACK);
    pair_cache_clear();
    wii_input_flush();
    cur_display = d;
    return d;
}

void gemu_display_destroy(GemuDisplay *d)
{
    if (!d) return;
    wii_menubar_free(d->menubar);
    if (cur_display == d) cur_display = NULL;
    free(d);
}

/* ── Input ────────────────────────────────────────────────────────────────── */

static void osk_move(GemuDisplay *d, int dr, int dc)
{
    if (dc) {                                   /* along the row, skipping gaps */
        int n = osk_rows[d->osk_row].n, c = d->osk_col;
        for (int t = 0; t < n; t++) {
            c = (c + dc + n) % n;
            if (osk_rows[d->osk_row].k[c].label) { d->osk_col = c; return; }
        }
        return;
    }
    /* up/down: the key in the next row under this one's middle */
    int x, y, w;
    key_rect(d->osk_row, d->osk_col, &x, &y, &w);
    int mid = x + w / 2;
    int r = (d->osk_row + dr + OSK_ROWS) % OSK_ROWS;
    int best = -1, best_dist = 1 << 30;
    for (int i = 0; i < osk_rows[r].n; i++) {
        if (!osk_rows[r].k[i].label) continue;
        int kx, ky, kw;
        key_rect(r, i, &kx, &ky, &kw);
        int dist = mid < kx ? kx - mid : mid > kx + kw ? mid - (kx + kw) : 0;
        if (dist < best_dist) { best_dist = dist; best = i; }
    }
    if (best >= 0) { d->osk_row = r; d->osk_col = best; }
}

static bool is_modifier(uint8_t k)
{
    return k == K_LSHIFT || k == K_RSHIFT || k == K_LCTRL || k == K_RCTRL ||
           k == K_LALT || k == K_RALT;
}

static void osk_type(GemuDisplay *d)
{
    const OskKey *k = &osk_rows[d->osk_row].k[d->osk_col];
    if (!k->label || d->osk_typing != K_NONE) return;
    if (is_modifier(k->key)) { d->osk_latched[k->key] = !d->osk_latched[k->key]; return; }
    d->osk_typing = k->key;
    d->osk_timer = OSK_HOLD;
}

/* One poll of the typed key: down with the latched modifiers for
 * OSK_HOLD polls, then up, and the modifiers with it. */
static void osk_tick(GemuDisplay *d)
{
    memset(d->osk_held, 0, sizeof d->osk_held);
    if (d->osk_typing == K_NONE) return;
    if (d->osk_timer > 0) {
        d->osk_held[d->osk_typing] = true;
        for (int k = 0; k < K_COUNT; k++)
            if (d->osk_latched[k]) d->osk_held[k] = true;
        d->osk_timer--;
    } else {
        d->osk_typing = K_NONE;
        memset(d->osk_latched, 0, sizeof d->osk_latched);
    }
}

/* The key under canvas point (x, y), as the cursor; false if none. */
static bool osk_hit(GemuDisplay *d, int px, int py)
{
    for (int r = 0; r < OSK_ROWS; r++)
        for (int i = 0; i < osk_rows[r].n; i++) {
            if (!osk_rows[r].k[i].label) continue;
            int x, y, w;
            key_rect(r, i, &x, &y, &w);
            if (px >= x && px < x + w && py >= y && py < y + OSK_KEY_H) {
                d->osk_row = r; d->osk_col = i;
                return true;
            }
        }
    return false;
}

static void read_usb(GemuDisplay *d, int *mdx, int *mdy, bool *ml, bool *mr)
{
#ifdef HW_RVL
    keyboard_event ke;
    while (KEYBOARD_GetEvent(&ke) > 0) {
        if (ke.type == KEYBOARD_DISCONNECTED) { memset(d->usb_held, 0, sizeof d->usb_held); continue; }
        if (ke.type != KEYBOARD_PRESSED && ke.type != KEYBOARD_RELEASED) continue;
        uint8_t k = hid_key(ke.keycode);
        if (k != K_NONE) d->usb_held[k] = ke.type == KEYBOARD_PRESSED;
    }
    static uint8_t buttons;
    mouse_event me;
    while (MOUSE_GetEvent(&me) > 0) {
        *mdx += me.rx; *mdy += me.ry;
        buttons = me.button;
    }
    if (buttons & 1) *ml = true;
    if (buttons & 2) *mr = true;
#else
    (void)d; (void)mdx; (void)mdy; (void)ml; (void)mr;
#endif
}

/*
 * This poll's mouse motion from the Wii Remote and the C stick, in picture
 * pixels (the machine's frame; the canvas shows it stretched to fill it).
 *
 * The Wii Remote moves the mouse as far as the pointer moved, so the
 * machine's cursor follows it.  A serial mouse only says how far it moved,
 * not where it is, and drivers speed fast moves up, so the two can drift
 * apart; going past an edge of the screen brings them together again - the
 * motion beyond it pins the cursor to that edge, and leaving the screen
 * near an edge pushes it all the way there.
 *
 * The C stick moves it at a speed that grows with the square of the tilt:
 * a pixel at a time when barely tilted, across the screen in about a
 * second when all the way.
 */
static void pointer_motion(GemuDisplay *d, const WiiPointer *wp, bool pointing, int *dx, int *dy)
{
    int cw = wii_video_width(), ch = wii_video_height();
    int pw = d->last_w > 0 ? d->last_w : cw, ph = d->last_h > 0 ? d->last_h : ch;
    long fx = 0, fy = 0;                 /* this poll's motion, in picture pixels x canvas size */

    if (pointing) {
        if (d->ir_was_on) {
            fx = (long)(wp->x - d->ir_x) * pw;
            fy = (long)(wp->y - d->ir_y) * ph;
        }
        d->ir_x = wp->x; d->ir_y = wp->y;
    } else if (d->ir_was_on && !wp->on_screen) {
        /* off the screen: if it went off near an edge, to that edge */
        if (d->ir_x < cw / 8)          fx = -2L * pw * cw;
        if (d->ir_x >= cw - cw / 8)    fx =  2L * pw * cw;
        if (d->ir_y < ch / 8)          fy = -2L * ph * ch;
        if (d->ir_y >= ch - ch / 8)    fy =  2L * ph * ch;
    }
    d->ir_was_on = pointing;

    /* C stick: t = tilt / WII_POINTER_STICK; t^2 * pw/60 pixels a frame */
    const long S = WII_POINTER_STICK;
    fx += (long)wp->stick_x * (wp->stick_x < 0 ? -wp->stick_x : wp->stick_x) * pw / 60 * cw / (S * S);
    fy += (long)wp->stick_y * (wp->stick_y < 0 ? -wp->stick_y : wp->stick_y) * pw / 60 * ch / (S * S);
    if (!wp->stick_x && !pointing) d->frac_x = 0;    /* at rest: no stray pixel later */
    if (!wp->stick_y && !pointing) d->frac_y = 0;

    /* to whole pixels, keeping the rest for the next poll */
    fx += d->frac_x; fy += d->frac_y;
    *dx += (int)(fx / cw); d->frac_x = (int)(fx % cw);
    *dy += (int)(fy / ch); d->frac_y = (int)(fy % ch);
}

static void redraw_if_needed(GemuDisplay *d);
#ifdef GEMU_WII_AUTOTEST
static void poll_timing(GemuDisplay *d);
#endif

uint32_t gemu_display_poll(GemuDisplay *d)
{
    redraw_if_needed(d);
#ifdef GEMU_WII_AUTOTEST
    poll_timing(d);
#endif
    WiiExit sys = wii_system_exit_requested();
    if (sys != WII_EXIT_NONE) { wii_request_exit(sys); d->quit = true; return 0; }

    WiiInput in = wii_input_poll(true);
    WiiPointer wp = wii_input_pointer();

    if (in.pressed & WII_BTN_PAUSE) {
        WiiExit why = wii_menubar_open(d->menubar);
        if (why != WII_EXIT_NONE) { wii_request_exit(why); d->quit = true; }
        gemu_monitor_wii_set_paused(d->mon, wii_menubar_paused(d->menubar));
        d->dirty = true;                         /* the menu bar is still on screen */
        wii_input_flush();
        memset(d->pad_held, 0, sizeof d->pad_held);
        d->ir_was_on = false;
        return 0;
    }
    bool osk_was_on = d->osk_on;
    if (in.pressed & WII_BTN_KEYPAD) d->osk_on = !d->osk_on;

    /* Pointer: the mouse moves in the machine's picture pixels, as a
     * desktop mouse moves it on upstream (see pointer_motion). */
    int dx = 0, dy = 0;
    bool left = false, right = false;
    bool pointing = wp.on_screen && d->ir_mouse && !d->osk_on;
    pointer_motion(d, &wp, pointing, &dx, &dy);
    if (pointing) { left = wp.ir_left; right = wp.ir_right; }
    if (wp.pad_left)  left = true;
    if (wp.pad_right) right = true;
    read_usb(d, &dx, &dy, &left, &right);
    if (d->osk_on) { dx = dy = 0; left = right = false; }
    d->ptr = (GemuPointerState){
        .x = -1, .y = -1, .rel_x = dx, .rel_y = dy,
        .button = left, .pressed = left && !d->ptr.button,
        .right_button = right, .right_pressed = right && !d->ptr.right_button,
    };

    /* Controllers: keys, or the on-screen keyboard while it's up. */
    memset(d->pad_held, 0, sizeof d->pad_held);
    if (d->osk_on) {
        if (wp.on_screen && osk_hit(d, wp.x, wp.y) && (in.pressed & (WII_BTN_X | WII_BTN_Y)))
            osk_type(d);                         /* pointing: A or B types */
        if (in.repeat & WII_BTN_LEFT)  osk_move(d, 0, -1);
        if (in.repeat & WII_BTN_RIGHT) osk_move(d, 0, 1);
        if (in.repeat & WII_BTN_UP)    osk_move(d, -1, 0);
        if (in.repeat & WII_BTN_DOWN)  osk_move(d, 1, 0);
        if (in.pressed & WII_BTN_ACCEPT) osk_type(d);
        if (in.pressed & WII_BTN_BACK)   d->osk_on = false;
    } else if (!osk_was_on) {
        uint32_t h = in.held;
        d->pad_held[K_UP]     = h & WII_BTN_UP;
        d->pad_held[K_DOWN]   = h & WII_BTN_DOWN;
        d->pad_held[K_LEFT]   = h & WII_BTN_LEFT;
        d->pad_held[K_RIGHT]  = h & WII_BTN_RIGHT;
        d->pad_held[K_RETURN] = h & WII_BTN_ACCEPT;
        d->pad_held[K_ESC]    = h & WII_BTN_BACK;
        if (!pointing) {
            d->pad_held[K_SPACE] = h & WII_BTN_X;
            d->pad_held[K_BKSP]  = h & WII_BTN_Y;
        }
    }
    /* The keyboard just closed: what's still held (the button that closed
     * it, the one that typed the last key) isn't a key until it's let go. */
    if (osk_was_on && !d->osk_on) wii_input_flush();
    osk_tick(d);
    return 0;
}

bool gemu_display_is_key_held(GemuDisplay *d, const char *name)
{
    for (int k = 0; k < K_COUNT; k++)
        if (strcmp(key_names[k], name) == 0)
            return d->usb_held[k] || d->pad_held[k] || d->osk_held[k];
    return false;
}

GemuPointerState gemu_display_get_pointer(const GemuDisplay *d) { return d->ptr; }

/* ── Output, flags ────────────────────────────────────────────────────────── */

void gemu_display_set_heads(GemuDisplay *d, const GemuDisplayHead *heads, int n)
{
    (void)heads;
    d->n_heads = n;
}

int  gemu_display_head(const GemuDisplay *d) { (void)d; return 0; }
bool gemu_display_head_shown(const GemuDisplay *d, int head) { (void)d; return head == 0; }

#ifdef GEMU_WII_AUTOTEST
/* Where a machine frame's time goes (one per poll): the machine (emulation,
 * its own rendering, the poll; not gemu_sleep_ms()'s sleeps), drawing the
 * picture, presenting it (conversion + the wait for the vertical blank) -
 * averaged over 60 frames, those not drawn included; frames a second, and
 * how many of them were drawn; and the busiest 60 frames (machine + draw)
 * so far.  m = machine, d = draw, p = present. */
static uint32_t shown_m, shown_d, shown_p, fps, drawn;
static uint32_t peak_m, peak_d, peak_p;      /* the busiest 60 frames so far */

static void add_timing(uint32_t mach_us, uint32_t draw_us, uint32_t present_us, uint32_t presents)
{
    static uint32_t sum_m, sum_d, sum_p, n;
    static u64 second;
    sum_m += mach_us; sum_d += draw_us; sum_p += present_us;
    if (++n == 60) {
        shown_m = sum_m / 60; shown_d = sum_d / 60; shown_p = sum_p / 60;
        if (shown_m + shown_d > peak_m + peak_d) { peak_m = shown_m; peak_d = shown_d; peak_p = shown_p; }
        sum_m = sum_d = sum_p = n = 0;
    }
    static uint32_t frames, shows;
    frames++;
    shows += presents;
    u64 now = gettime();
    if (!second) second = now;
    if (ticks_to_millisecs(diff_ticks(second, now)) >= 1000) {
        fps = frames; drawn = shows;
        frames = shows = 0; second = now;
    }
}

/* At each poll: the machine frame since the last one. */
static void poll_timing(GemuDisplay *d)
{
    u64 now = gettime();
    uint32_t slept = wii_slept_us - d->slept_at_poll;
    if (d->last_poll) {
        uint32_t loop = (uint32_t)ticks_to_microsecs(diff_ticks(d->last_poll, now));
        uint32_t other = d->draw_us + d->present_us + slept;
        add_timing(loop > other ? loop - other : 0, d->draw_us, d->present_us, d->presents);
    }
    d->last_poll = now;
    d->slept_at_poll = wii_slept_us;
    d->draw_us = d->present_us = d->presents = 0;
}

static void draw_timing(void)
{
    int y = wii_video_height() - 10;
    wii_video_fill(0, y - 1, wii_video_width(), 10, WII_COL_BLACK);
    wii_video_textf(4, y, 1, WII_COL_WHITE,
                    "m %u + d %u + p %u us %u fps (%u drawn), busiest m %u + d %u + p %u",
                    shown_m, shown_d, shown_p, fps, drawn, peak_m, peak_d, peak_p);
}
#endif

static bool overlay_wanted(const GemuDisplay *d) { return d->osk_on || d->paused; }

/* The last frame up: the picture alone straight to the framebuffer, with
 * something over it (the on-screen keyboard, "CPU halted") through the
 * canvas. */
static void show(GemuDisplay *d)
{
    int ch = wii_video_height();
#ifdef GEMU_WII_AUTOTEST
    u64 t0 = gettime();
    const int band = ch - 11;            /* the timing line, from the canvas */
#else
    const int band = ch;
#endif
    bool overlay = overlay_wanted(d);
    if (overlay) {
        draw_frame(d);
    } else if (d->last_px) {
        ipair_update(d->last_pal, d->last_mask);
        draw_indexed_direct(d->last_px, d->last_mask, d->last_w, d->last_h, ch);
    } else if (d->last) {
        draw_picture_direct(d->last, d->last_w, d->last_h, ch);
    } else {
        overlay = true;                  /* no picture yet: a black canvas */
        draw_frame(d);
    }
#ifdef GEMU_WII_AUTOTEST
    draw_timing();
    u64 t1 = gettime();
#endif
    if (overlay) wii_video_present();
    else wii_video_present_direct(band, ch);   /* canvas rows over it */
#ifdef GEMU_WII_AUTOTEST
    u64 t2 = gettime();
    d->draw_us += (uint32_t)ticks_to_microsecs(diff_ticks(t0, t1));
    d->present_us += (uint32_t)ticks_to_microsecs(diff_ticks(t1, t2));
    d->presents++;
#endif
    d->presented = true;
    d->overlay_shown = overlay;
    d->dirty = false;
}

/* At a poll: the machine sent no frame since the last one (its picture is
 * unchanged), but what's around it changed - the keyboard came up, moved
 * or went away, the machine halted, the menu bar closed: the last frame
 * again.  (While the keyboard is up, every frame.) */
static void redraw_if_needed(GemuDisplay *d)
{
    if (!d->presented && (d->last_px || d->last) &&
        (d->dirty || overlay_wanted(d) || d->overlay_shown))
        show(d);
    d->presented = false;
}

void gemu_display_render_head(GemuDisplay *d, int head, const uint32_t *argb, int w, int h)
{
    if (head != 0) return;
    d->last = argb; d->last_px = NULL;
    d->last_w = w; d->last_h = h;
    show(d);
}

bool gemu_display_can_render_indexed(const GemuDisplay *d) { return d != NULL; }

void gemu_display_render_indexed(GemuDisplay *d, const uint8_t *px, const uint32_t *pal,
                                 unsigned mask, int w, int h)
{
    if (!d || !px || !pal) return;
    if (mask > 0x0F) {                   /* more colours than ipair[] has: as ARGB */
        static uint32_t *argb;
        static size_t cap;
        size_t n = (size_t)w * (size_t)h;
        if (n > cap) {
            uint32_t *p = realloc(argb, n * sizeof *p);
            if (!p) return;
            argb = p; cap = n;
        }
        for (size_t i = 0; i < n; i++) argb[i] = pal[px[i] & mask];
        gemu_display_render_head(d, 0, argb, w, h);
        return;
    }
    d->last_px = px; d->last_pal = pal; d->last_mask = mask;
    d->last = NULL;
    d->last_w = w; d->last_h = h;
    show(d);
}

void gemu_display_set_paused(GemuDisplay *d, bool paused) { d->paused = paused; }
bool gemu_display_should_quit(const GemuDisplay *d)       { return d->quit; }
bool gemu_display_reset_requested(const GemuDisplay *d)   { return d->reset; }
void gemu_display_clear_flags(GemuDisplay *d)             { d->reset = false; }
