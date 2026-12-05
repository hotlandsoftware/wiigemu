#pragma once
#include <stdbool.h>
#include "gemu/menu.h"
#include "gemu/wii.h"

/*
 * The in-game menu bar, opened with HOME: the same menus, look and
 * navigation as upstream GEMU's SDL window menu bar (gemu_menubar_sdl.c),
 * driven by the D-pad, over the frozen game.  The menu contents use
 * upstream's model (gemu/menu.h); the standard bar is
 *
 *   Machine  Pause, Reset, <machine items>, Back to ROM list, Exit to HBC
 *   Input    <machine items>                   (hidden when empty)
 *   ...      <machine menus>, e.g. Console, Video
 *   Help     About GEMU
 *
 * D-pad: up/down items, right opens a submenu or the next menu, left goes
 * back a level or to the previous menu.  2 / A selects, 1 / B goes back,
 * HOME closes.  (GameCube: A / B / START.)
 */

typedef struct {
    void (*reset)(void *ud);
    /* Add machine items to the Machine menu (after Reset) / the Input menu. */
    void (*machine_items)(void *ud, GemuMenu *machine);
    void (*input_items)(void *ud, GemuMenu *input);
    /* Add the machine's own top-level menus (between Input and Help). */
    void (*menus)(void *ud, GemuMenu *bar);
    void (*draw_frame)(void *ud);   /* redraw the game underneath */
    void  *ud;
} WiiMenubarHooks;

typedef struct WiiMenubar WiiMenubar;

WiiMenubar *wii_menubar_new(const WiiMenubarHooks *hooks);
void        wii_menubar_free(WiiMenubar *mb);

/*
 * Show the bar with the Machine menu open and run it until it closes.
 * Returns WII_EXIT_NONE to keep playing, or why the user is leaving.
 */
WiiExit     wii_menubar_open(WiiMenubar *mb);

/* Machine > Pause. Machines don't advance while this is set. */
bool        wii_menubar_paused(const WiiMenubar *mb);

/* Height of the bar in pixels (the game may want to keep clear of it). */
int         wii_menubar_height(void);
