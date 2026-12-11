#include "gemu/menu_wii.h"
#include "gemu/video_wii.h"
#include "gemu/input_wii.h"

#include <gccore.h>
#include <ogc/lwp_watchdog.h>
#include <stdio.h>
#include <string.h>

/* ── Full-screen list ────────────────────────────────────────────────────── */

#define LIST_Y      84
#define LIST_ROW    24
#define BAR_H       64

int wii_list_rows(void)
{
    return (wii_video_height() - LIST_Y - BAR_H - 32) / LIST_ROW;
}

void wii_list_navigate(int n, unsigned repeat, int *sel, int *top)
{
    const int rows = wii_list_rows();
    if (n <= 0) { *sel = *top = 0; return; }
    if (repeat & WII_BTN_UP)    *sel = (*sel + n - 1) % n;
    if (repeat & WII_BTN_DOWN)  *sel = (*sel + 1) % n;
    if (repeat & WII_BTN_LEFT)  { *sel -= rows; if (*sel < 0) *sel = 0; }
    if (repeat & WII_BTN_RIGHT) { *sel += rows; if (*sel >= n) *sel = n - 1; }
    if (*sel >= n) *sel = n - 1;
    if (*sel < *top) *top = *sel;
    if (*sel >= *top + rows) *top = *sel - rows + 1;
}

void wii_list_draw(const WiiList *l, int sel, int top)
{
    const int W = wii_video_width(), H = wii_video_height();
    const int rows = wii_list_rows();
    wii_video_clear(WII_COL_BLACK);

    wii_video_fill(0, 0, W, BAR_H, WII_COL_DARK);
    int x = 32;
    if (l->pre)  x = wii_video_text(x, 24, 2, WII_COL_WHITE, l->pre);
    x = wii_video_text(x, 24, 2, WII_COL_ACCENT, "GEMU");
    if (l->post) wii_video_text(x, 24, 2, WII_COL_WHITE, l->post);
    wii_video_textf(W - 32 - wii_video_text_width(2, "v" GEMU_VERSION_STR), 24, 2,
                    WII_COL_GREY, "v%s", GEMU_VERSION_STR);

    for (int r = 0; r < rows && top + r < l->n; r++) {
        int i = top + r, y = LIST_Y + r * LIST_ROW;
        if (i == sel) wii_video_fill(24, y - 4, W - 48, LIST_ROW, WII_COL_SELECT);
        char label[37];
        snprintf(label, sizeof(label), "%s", l->labels[i]);
        wii_video_text(40, y, 2,
                       l->highlight && l->highlight[i] ? WII_COL_ACCENT : WII_COL_WHITE,
                       label);
    }
    if (l->n > rows)
        wii_video_textf(W - 40 - wii_video_text_width(2, "000/000"),
                        LIST_Y + rows * LIST_ROW + 4, 2, WII_COL_GREY,
                        "%3d/%d", sel + 1, l->n);
    if (l->empty_hint)
        wii_video_text(40, LIST_Y + (l->n + 1) * LIST_ROW, 2, WII_COL_GREY, l->empty_hint);

    wii_video_fill(0, H - BAR_H, W, BAR_H, WII_COL_DARK);
    if (l->status && *l->status)
        wii_video_text(32, H - 56, 2, l->status_error ? WII_COL_ERROR : WII_COL_GREY,
                       l->status);
    if (l->footer)
        wii_video_text(32, H - 30, 2, WII_COL_GREY, l->footer);
    wii_video_present();
}

/* ── Pages in the 8x16 font (Netplay, machine settings) ──────────────────── */

#define GW      WII_VIDEO_GLYPH16_W
#define GH      WII_VIDEO_GLYPH16_H

int wii_page_text(int x, int y, uint8_t c, const char *s, int max)
{
    char buf[256];
    if (max < 0) max = 0;
    if (max > (int)sizeof(buf) - 1) max = (int)sizeof(buf) - 1;
    size_t n = strnlen(s, (size_t)max);
    memcpy(buf, s, n);
    buf[n] = '\0';
    return wii_video_text16(x, y, c, buf);
}

void wii_page_title(const char *heading, const char *right)
{
    const int W = wii_video_width();
    wii_video_fill(0, 0, W, WII_PAGE_TITLE_H, WII_COL_DARK);
    int x = wii_video_text(WII_PAGE_MARGIN, 14, 2, WII_COL_WHITE, heading);
    if (right) wii_page_text(x + 24, 18, WII_COL_GREY, right, (W - WII_PAGE_MARGIN - x - 24) / GW);
}

void wii_page_footer(const char *hint)
{
    const int W = wii_video_width(), H = wii_video_height();
    wii_video_fill(0, H - WII_PAGE_FOOT_H, W, WII_PAGE_FOOT_H, WII_COL_DARK);
    wii_page_text(WII_PAGE_MARGIN, H - WII_PAGE_FOOT_H + 7, WII_COL_GREY, hint,
                  (W - 2 * WII_PAGE_MARGIN) / GW);
}

/* ── On-screen keyboard ──────────────────────────────────────────────────── */

#define KB_COLS 12
static const char *const kb_keys[2][4] = {
    { "1234567890-=", "qwertyuiop[]", "asdfghjkl;'\\", "zxcvbnm,./`~" },
    { "!@#$%^&*()_+", "QWERTYUIOP{}", "ASDFGHJKL:\"|", "ZXCVBNM<>?`~" },
};
static const char *const kb_special[4] = { "Shift", "Space", "Del", "Done" };

static uint32_t now_ms(void) { return (uint32_t)ticks_to_millisecs(gettime()); }

bool wii_keyboard(const char *heading, const char *prompt, char *buf, size_t max,
                  bool (*abandon)(void *ud), void *ud)
{
    char edit[256];
    snprintf(edit, sizeof(edit), "%s", buf);
    if (max >= sizeof(edit)) max = sizeof(edit) - 1;
    int r = 1, c = 0;
    bool shift = false;
    wii_input_flush();
    for (;;) {
        WiiInput in = wii_input_poll(false);
        if (wii_system_exit_requested() != WII_EXIT_NONE) return false;
        if (abandon && abandon(ud)) { wii_input_flush(); return false; }
        size_t len = strlen(edit);
        bool press = false, done = false;
        if (in.repeat & WII_BTN_UP)    r = (r + 4) % 5;
        if (in.repeat & WII_BTN_DOWN)  r = (r + 1) % 5;
        if (in.repeat & WII_BTN_LEFT)  c = r == 4 ? (c / 3 * 3 + KB_COLS - 3) % KB_COLS : (c + KB_COLS - 1) % KB_COLS;
        if (in.repeat & WII_BTN_RIGHT) c = r == 4 ? (c / 3 * 3 + 3) % KB_COLS : (c + 1) % KB_COLS;
        if (in.pressed & WII_BTN_PAUSE) { wii_input_flush(); return false; }
        if (in.pressed & WII_BTN_MINUS) shift = !shift;
        if (in.pressed & WII_BTN_PLUS)  done = true;
        if (in.repeat & WII_BTN_BACK && len) edit[len - 1] = '\0';
        if (in.pressed & WII_BTN_ACCEPT) press = true;
        if (press && r < 4) {
            if (len < max) { edit[len] = kb_keys[shift][r][c]; edit[len + 1] = '\0'; }
        } else if (press) {
            switch (c / 3) {
            case 0: shift = !shift; break;
            case 1: if (len < max) { edit[len] = ' '; edit[len + 1] = '\0'; } break;
            case 2: if (len) edit[len - 1] = '\0'; break;
            case 3: done = true; break;
            }
        }
        if (done) {
            snprintf(buf, max + 1, "%s", edit);
            wii_input_flush();
            return true;
        }

        const int W = wii_video_width();
        const int cw = 44, ch = 40, kx = (W - KB_COLS * cw) / 2, ky = 150;
        wii_video_clear(WII_COL_BLACK);
        wii_page_title(heading, prompt);
        wii_video_fill(kx - 4, 80, KB_COLS * cw + 8, 36, WII_COL_BTN_DARK);
        int cols = (KB_COLS * cw) / GW - 2;
        int from = (int)strlen(edit) > cols ? (int)strlen(edit) - cols : 0;
        int ex = wii_page_text(kx + 4, 90, WII_COL_WHITE, edit + from, cols);
        if ((now_ms() / 400) & 1) wii_video_fill(ex + 1, 88, 2, GH + 2, WII_COL_ACCENT);
        for (int y = 0; y < 4; y++)
            for (int x = 0; x < KB_COLS; x++) {
                bool sel = y == r && x == c;
                wii_video_fill(kx + x * cw + 2, ky + y * ch + 2, cw - 4, ch - 4,
                               sel ? WII_COL_SELECT : WII_COL_KEY);
                char k[2] = { kb_keys[shift][y][x], 0 };
                wii_page_text(kx + x * cw + (cw - GW) / 2, ky + y * ch + (ch - GH) / 2, WII_COL_WHITE, k, 1);
            }
        for (int k = 0; k < 4; k++) {
            bool sel = r == 4 && c / 3 == k;
            int x = kx + k * 3 * cw, y = ky + 4 * ch;
            wii_video_fill(x + 2, y + 2, 3 * cw - 4, ch - 4,
                           sel ? WII_COL_SELECT : k == 0 && shift ? WII_COL_KEY_HELD : WII_COL_KEY);
            const char *l = kb_special[k];
            wii_page_text(x + (3 * cw - (int)strlen(l) * GW) / 2, y + (ch - GH) / 2, WII_COL_WHITE, l, 8);
        }
        wii_page_footer("A: Type  B: Delete  " WII_KEY_MINUS ": Shift  " WII_KEY_PLUS ": Done  "
                        WII_KEY_HOME ": Cancel");
        wii_video_present();
    }
}
