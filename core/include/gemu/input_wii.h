#pragma once
#include <stdbool.h>
#include <stdint.h>

/*
 * Controller abstraction: Wii Remote (+ Classic Controller) and GameCube pad,
 * merged into one set of logical buttons.
 *
 * The Wii Remote is always read held sideways, D-pad on the left (NES
 * style), so its D-pad is rotated everywhere.  `game` only changes the
 * buttons: in menus A or 2 accepts and B or 1 goes back; in game 2/1 are
 * the face buttons and A/B extra keys.
 */
enum {
    WII_BTN_UP      = 1u << 0,
    WII_BTN_DOWN    = 1u << 1,
    WII_BTN_LEFT    = 1u << 2,
    WII_BTN_RIGHT   = 1u << 3,
    WII_BTN_ACCEPT  = 1u << 4,   /* menu: A / 2      game: 2 / GC A          */
    WII_BTN_BACK    = 1u << 5,   /* menu: B / 1      game: 1 / GC B          */
    WII_BTN_X       = 1u << 6,   /* game: Wiimote A / GC X                   */
    WII_BTN_Y       = 1u << 7,   /* game: Wiimote B / GC Y                   */
    WII_BTN_KEYPAD  = 1u << 8,   /* -/+ / GC Z: keypad; menus: rescan        */
    WII_BTN_PAUSE   = 1u << 9,   /* HOME / GC START                          */
    WII_BTN_MINUS   = 1u << 10,  /* - (Wiimote, Classic) / GC Y              */
    WII_BTN_PLUS    = 1u << 11,  /* + (Wiimote, Classic) / GC X              */
};

#define WII_INPUT_PORTS 4

typedef struct {
    uint32_t held;      /* all controllers together */
    uint32_t port[WII_INPUT_PORTS];   /* held, per controller: Wii Remote n | GC pad n */
    uint32_t pressed;   /* went down this frame */
    uint32_t repeat;    /* pressed + auto-repeat while held (menus) */
} WiiInput;

void wii_input_init(void);
/* Poll all controllers.  `game` selects the in-game button layout. */
WiiInput wii_input_poll(bool game);

/* Ignore every button currently down until it is released (e.g. the A
 * press that chose a menu item must not reach the game). */
void wii_input_flush(void);

/*
 * Pointing devices for machines with a mouse, from the last poll:
 *
 *   Wii Remote 1   its IR pointer: on_screen, and x/y in canvas pixels
 *                  (a little past the canvas's edges while it still sees
 *                  the sensor bar); buttons A (left) and B (right)
 *   GameCube pad 1 its C stick, past a dead zone (-STICK..STICK, right and
 *                  down positive); buttons R (left) and L (right), the
 *                  triggers counting from half way down
 */
#define WII_POINTER_STICK 80
typedef struct {
    bool on_screen;              /* Wii Remote pointing at the screen */
    int  x, y;                   /* where, when on_screen */
    bool ir_left, ir_right;      /* its A / B */
    int  stick_x, stick_y;       /* C stick, 0 in its dead zone */
    bool pad_left, pad_right;    /* R / L */
} WiiPointer;
WiiPointer wii_input_pointer(void);

#ifdef GEMU_WII_AUTOTEST
/* tests/autotest_wii.c: the script as raw buttons of Wii Remote 1 (WPAD_*),
 * or on the GameCube of pad 1 (PAD_*). */
uint32_t wii_autotest_pad(void);
/* What wii_autotest_pad() gave last, without moving the script on. */
uint32_t wii_autotest_held(void);
/* Script finished (AUTOTEST=N): machines stop advancing. */
bool     wii_autotest_frozen(void);
/* The script's Wii Remote pointer: true and where (canvas pixels) while it
 * points at the screen. */
bool     wii_autotest_ir(int *x, int *y);
/* The script's C stick on pad 1 (-128..127 each, up positive), and R. */
void     wii_autotest_cstick(int *cx, int *cy, bool *r);
#endif

/* Set by the Wii/Wii Remote power or reset buttons. */
extern volatile bool wii_input_power_requested;
extern volatile bool wii_input_reset_requested;
