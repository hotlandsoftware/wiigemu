#pragma once
/*
 * Netplay on the Wii: one session for the whole run (upstream's
 * gemu/netplay.h, Kaillera), the Netplay screen that drives it, and the
 * in-game notices.  The machine plays the game itself through the session
 * (netplay_take_start / netplay_frame ...), as upstream's machines do.
 *
 * The session lives as long as GEMU does, so it stays connected while you
 * go back to the ROM list and load another game; the loaded game is what
 * Create Game offers (wii_netplay_set_game).
 */
#include <stdbool.h>
#include "gemu/netplay.h"
#include "gemu/menu.h"

/* The session (created on first use), or NULL out of memory. */
Netplay *wii_netplay(void);
/* What Create Game offers: the loaded ROM's netplay name, or NULL. */
void     wii_netplay_set_game(const char *game);
/* GEMU is exiting: leave the server properly (it lists us until we say
 * goodbye or it times us out). */
void     wii_netplay_shutdown(void);

/*
 * The Netplay screen: pick a server and connect, then the lobby (games,
 * chat), the game you're in, Start.  Runs until closed, or until a game
 * starts - the machine then powers on for it.  While it's open the machine
 * doesn't run, so in a game everyone waits.
 */
void     wii_netplay_screen(void);

/* Netplay > Connect... / Lobby... / Disconnect, for a machine's menu bar. */
void     wii_netplay_menu(GemuMenu *bar);

/*
 * In-game notices: the newest log lines (chat, players joining or
 * dropping, "*** Desync") for a few seconds after they arrive, drawn into
 * the canvas at the bottom of the screen.  Returns the canvas rows drawn,
 * [*y0, *y1) - empty when there's nothing to show.
 */
void     wii_netplay_notices(int *y0, int *y1);
