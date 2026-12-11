#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "gemu/wii.h"

/* ── Full-screen list (home screen, ROM browser)   ──────────────────────── */

typedef struct {
    /* Header: pre + "GEMU" (gold) + post, e.g. "Welcome to " / "!". */
    const char  *pre;
    const char  *post;
    const char **labels;
    const bool  *highlight;      /* optional: draw these labels in accent */
    int          n;
    const char  *empty_hint;     /* shown when n == 0 (or only builtins) */
    const char  *status;         /* message line above the footer */
    bool         status_error;
    const char  *footer;         /* controls help */
} WiiList;

int  wii_list_rows(void);        /* visible rows */
/* Applies up/down/page input to *sel / *top. */
void wii_list_navigate(int n, unsigned repeat, int *sel, int *top);
void wii_list_draw(const WiiList *l, int sel, int top);   /* and present */

/* ── Pages in the 8x16 font (Netplay, machine settings) ─────────────────── */

#define WII_PAGE_TITLE_H  44
#define WII_PAGE_FOOT_H   30
#define WII_PAGE_MARGIN   24
#define WII_PAGE_ROW      18

/* At most max characters of s at (x, y); returns the end x. */
int  wii_page_text(int x, int y, uint8_t c, const char *s, int max);
/* The title bar: heading in the big font, right in grey beside it. */
void wii_page_title(const char *heading, const char *right);
/* The controls line at the bottom. */
void wii_page_footer(const char *hint);

/*
 * The on-screen keyboard: edit buf (at most max characters) under a title
 * bar of heading and prompt.  A types, B deletes, + done, - shift, HOME
 * cancels.  False when cancelled (buf unchanged), also as soon as
 * abandon(ud) says so (NULL: never).
 */
bool wii_keyboard(const char *heading, const char *prompt, char *buf, size_t max,
                  bool (*abandon)(void *ud), void *ud);
