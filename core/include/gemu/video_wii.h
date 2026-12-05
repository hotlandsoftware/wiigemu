#pragma once
#include <stdbool.h>
#include <stdint.h>

/*
 * Minimal framebuffer video for the Wii port.
 *
 * Everything is drawn into an 8-bit palette-indexed canvas the size of the
 * external framebuffer (640x480 NTSC / 640x574 PAL).  wii_video_present()
 * converts it to the Wii's native YUYV format into the back XFB and flips
 * on the next vertical blank.
 */

enum {
    WII_COL_BLACK,
    WII_COL_WHITE,
    WII_COL_GREY,
    WII_COL_DARK,
    WII_COL_ACCENT,     /* Octo yellow */
    WII_COL_SELECT,     /* menu highlight bar */
    WII_COL_ERROR,
    WII_COL_GAME_BG,    /* per-ROM, set by the CHIP-8 frontend */
    WII_COL_GAME_FG,
    WII_COL_KEY,        /* on-screen keypad cell */
    WII_COL_KEY_HELD,
    /* Menu bar, same colours as upstream gemu_menubar_sdl.c */
    WII_COL_BAR_BG,
    WII_COL_BAR_HI,
    WII_COL_MENU_BG,
    WII_COL_MENU_FG,
    WII_COL_MENU_DIS,
    WII_COL_MENU_HI,     /* also the dialog title bar */
    WII_COL_MENU_HIFG,
    WII_COL_BORDER,
    WII_COL_BTN_FACE,    /* also the dialog frame */
    WII_COL_BTN_DARK,
    WII_COL_COUNT,
    /* 128..255: the emulated machine's own palette (wii_video_set_color). */
    WII_COL_MACHINE = 128,
};

void wii_video_init(void);
int  wii_video_width(void);
int  wii_video_height(void);

void wii_video_set_color(int idx, uint32_t rgb);   /* 0xRRGGBB */

void wii_video_clear(uint8_t c);
void wii_video_fill(int x, int y, int w, int h, uint8_t c);
void wii_video_frame(int x, int y, int w, int h, int t, uint8_t c);

/* 8x8 CGA font, scaled; transparent background. Returns end x. */
int  wii_video_text(int x, int y, int scale, uint8_t c, const char *s);
int  wii_video_textf(int x, int y, int scale, uint8_t c, const char *fmt, ...)
     __attribute__((format(printf, 5, 6)));
int  wii_video_text_width(int scale, const char *s);

/* IBM VGA 8x16 font (the upstream menu bar font), unscaled. */
int  wii_video_text16(int x, int y, uint8_t c, const char *s);
#define WII_VIDEO_GLYPH16_W 8
#define WII_VIDEO_GLYPH16_H 16

/* Blit a 1bpp-per-byte bitmap (0 = bg, non-zero = fg) scaled up. */
void wii_video_blit_mono(const uint8_t *src, int sw, int sh,
                     int x, int y, int scale, uint8_t fg, uint8_t bg);

/* Direct access for machine blits: width * height bytes, row-major. */
uint8_t *wii_video_canvas(void);

/* Phosphor: blend every frame 50/50 with the previous one (hides the
 * flicker of games that multiplex sprites on alternate frames). */
void wii_video_set_phosphor(bool on);

/* Convert + flip; blocks until vertical blank. */
void wii_video_present(void);

/*
 * Direct mode, for machine pictures drawn every frame: the machine writes
 * the next framebuffer itself, as YUYV words (two canvas-width pixels
 * each: width / 2 words per row), skipping the canvas and its conversion,
 * then presents it.  Canvas rows [y0, y1) are converted over it (text).
 * Phosphor doesn't apply.  The pointer changes with every present.
 */
uint32_t *wii_video_direct(void);
/* Every word of these framebuffer rows is about to be written: claim their
 * cache lines without reading them from memory first (dcbz), which
 * otherwise costs as much as the drawing.  row: 32-byte aligned; words: a
 * multiple of 8 (whole cache lines). */
static inline void wii_video_claim(uint32_t *row, int words)
{
    for (char *p = (char *)row, *e = (char *)(row + words); p < e; p += 32)
        __asm__ volatile("dcbz 0,%0" : : "r"(p) : "memory");
}
uint32_t  wii_video_yuyv(uint8_t a, uint8_t b);   /* the word for canvas colours a, b */
void      wii_video_present_direct(int y0, int y1);
/* Direct mode: canvas rows [y0, y1) over the next framebuffer now (more
 * text than present_direct's one band). */
void      wii_video_direct_rows(int y0, int y1);
/* Vblanks since wii_video_init (counts up, wraps), and how many a second. */
uint32_t  wii_video_retraces(void);
float     wii_video_refresh_hz(void);

/* Time the last present spent converting the canvas (before the vsync wait). */
extern uint32_t wii_video_convert_us;
