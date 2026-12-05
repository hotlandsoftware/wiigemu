#pragma once
#include <stdbool.h>
#include <stddef.h>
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
