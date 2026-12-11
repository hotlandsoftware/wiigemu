#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/*
 * GEMU for Wii - application framework shared by every machine.
 *
 * The Wii build has no command line, monitor or SDL; a machine family is
 * instead described by a WiiMachine (registered in src/main.c, defined in
 * src/<family>_setup.c), and the framework provides the ROM browser, the
 * HOME menu bar and the video/input/audio backends (gemu/video_wii.h etc.).
 */

#include "gemu/gemu.h"        /* GEMU_VERSION_STR, shared with upstream */

/* What the user asked for when leaving a machine or menu. */
typedef enum {
    WII_EXIT_NONE,        /* keep going */
    WII_EXIT_TO_MENU,     /* back to the ROM browser */
    WII_EXIT_TO_LOADER,   /* back to the Homebrew Channel (GameCube: reset) */
    WII_EXIT_POWEROFF,
} WiiExit;

struct WiiMachineConfig;             /* gemu/machines_wii.h */

typedef struct WiiMachine {
    const char *name;               /* "chip8"; ROMs live in sd:/gemu/<name>/ */
    const char *description;        /* "CHIP-8" */
    const char *title;              /* ROM list header, if description is too long */
    const char *const *extensions;  /* NULL-terminated, e.g. ".ch8" */
    const char *builtin_label;      /* non-NULL: offer a built-in program */
    /*
     * Run until the user leaves.  rom_path is NULL for the built-in program.
     * On load failure call wii_set_error() and return WII_EXIT_TO_MENU.
     */
    WiiExit (*run)(const char *rom_path);
    /* Non-NULL: machines can be set up and saved under a name (the ROM
     * browser's "Create new...", gemu/machines_wii.h). */
    const struct WiiMachineConfig *config;
} WiiMachine;

/* Bring up video, input, audio and storage; remembers the app directory. */
void        wii_init(int argc, char **argv);
void        wii_shutdown(WiiExit why);
bool        wii_storage_ok(void);
const char *wii_app_dir(void);      /* "sd:/apps/gemu" or "" */

/* Where WII_EXIT_TO_LOADER goes, for menus. */
#ifdef HW_RVL
#define WII_LOADER_EXIT "Exit to Homebrew Channel"
#else
#define WII_LOADER_EXIT "Exit (reset)"
#endif

/* Button names for on-screen hints: the Wii Remote's, or the GameCube pad
 * buttons they map to (input_wii.c: Y is MINUS, X is PLUS, START is HOME). */
#ifdef HW_RVL
#define WII_KEY_MINUS "-"
#define WII_KEY_PLUS  "+"
#define WII_KEY_HOME  "HOME"
#else
#define WII_KEY_MINUS "Y"
#define WII_KEY_PLUS  "X"
#define WII_KEY_HOME  "START"
#endif

/* Storage the ROM browser searches, in order ("%s" = machine name). */
extern const char *const wii_rom_dirs[];

#ifdef GEMU_EMBED
bool        wii_embed_mount(void);  /* core/src/embed_fs.c */
#endif

/*
 * How a machine's run loop tells its setup code why it stopped (the
 * chip8_machine_run()-style APIs return void): request, then take.
 */
void        wii_request_exit(WiiExit why);
WiiExit     wii_take_exit(void);           /* and reset to WII_EXIT_NONE */

/* Microseconds gemu_sleep_ms() has slept (counts up, wraps): the autotest's
 * timing leaves them out of the machine's time. */
extern uint32_t wii_slept_us;

/* Power / reset buttons, checked by every loop.  WII_EXIT_NONE if neither. */
WiiExit     wii_system_exit_requested(void);

/* Last load error, shown by the ROM browser. */
void        wii_set_error(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
const char *wii_error(void);
void        wii_clear_error(void);

bool        wii_machine_handles(const WiiMachine *m, const char *path);

/*
 * ROM browser for one machine.  Returns WII_EXIT_NONE with *rom set to the
 * chosen path (NULL = built-in program) - or, for a machine with saved
 * setups (m->config), *saved to the chosen one's id (else NULL) -
 * WII_EXIT_TO_MENU when the user goes back (only offered if can_go_back),
 * or a loader / power-off request.  Creating, changing and deleting saved
 * machines happens in here.  The returned strings stay valid until the
 * next call.
 */
WiiExit     wii_browser_run(const WiiMachine *m, bool can_go_back, const char **rom,
                            const char **saved);
