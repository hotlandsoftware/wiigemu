/*
 * Scripted input for unattended runs in Dolphin (`make AUTOTEST=1`, or
 * `AUTOTEST=N` to stop the script and freeze the machine at poll N).
 *
 * The script is in logical buttons, by input poll (one per video frame), and
 * walks the CHIP-8 flow: pick CHIP-8 on the home screen, run the built-in demo, toggle the keypad, steer,
 * pick a speed from the HOME menu bar, go back to the ROM list, run the 3rd
 * entry, open About and Pause, load the 4th (broken) entry, go back home;
 * then Atari 2600: run the built-in test cart, scroll, fire, Game Reset,
 * Console > B&W, Video > Palette, back to the ROM list, broken.a26, home;
 * then the NES: run the 2nd ROM (smb.nes, when staged), Start, run right
 * and jump, Video > Picture > Square pixels, ROM list, broken.nes, home.
 *
 * Presses are fed in as a sideways Wii Remote's raw buttons (GameCube: pad
 * 1's; see wii_autotest_pad), so they go through the real controller mapping.
 *
 * Useful freeze points: 20 home screen, 45 ROM list, 140 game, 200 keypad focused, 330 key 6 held, 440 Machine menu, 515 Speed
 * submenu, 850 About box, 890 paused game, 1040 load error, 1070 home.
 * 2600: 1150 test cart, 1280 scrolled, 1340 fire held, 1480 Console menu,
 * 1560 B&W, 1650 Video > Palette, 1690 phosphor on, 1800 load error, 1840 home.
 * NES: 1900 ROM list, 2000 title, 2500 running, 2895 Picture menu,
 * 2960 square pixels, 3100 load error, end: home.
 */
#include "gemu/input_wii.h"

#include <stddef.h>
#include <gccore.h>
#ifdef HW_RVL
#include <wiiuse/wpad.h>
#endif

#if defined(GEMU_WII_AUTOTEST_SCRIPT_IBM5150)
/*
 * The IBM PC 5150 (make AUTOTEST_SCRIPT=ibm5150; tools/run-dolphin.sh
 * --script=ibm5150 roms/ibm5150, which stages its ROMs and DOS330-1.IMG):
 * from the home screen pick it, boot DOS 3.30 from drive A:, Enter at the
 * date and time prompts, then type DIR on the on-screen keyboard and Enter.
 * Freeze points: 120 POST, 1600 date prompt, 1900 A> prompt, 2000 keyboard,
 * 2200 DIR listing.
 */
static const struct { int frame, len; uint32_t btn; } autotest_script[] = {
    {  20, 2, WII_BTN_DOWN }, {  30, 2, WII_BTN_DOWN },     /* home: -> IBM PC 5150  */
    {  50, 2, WII_BTN_ACCEPT },                             /* disk list             */
    {  80, 2, WII_BTN_DOWN }, {  85, 2, WII_BTN_DOWN },     /* past Create new...    */
    {  90, 2, WII_BTN_ACCEPT },                             /* DOS330-1.IMG: boot    */
    { 1700, 4, WII_BTN_ACCEPT },                            /* Enter: date           */
    { 1800, 4, WII_BTN_ACCEPT },                            /* Enter: time           */
    { 1900, 2, WII_BTN_KEYPAD },                            /* on-screen keyboard    */
    { 1920, 2, WII_BTN_RIGHT }, { 1925, 2, WII_BTN_RIGHT }, /* A -> D                */
    { 1930, 2, WII_BTN_ACCEPT },                            /* d                     */
    { 1940, 2, WII_BTN_UP },                                /* D -> E (row above)    */
    { 1945, 2, WII_BTN_RIGHT }, { 1950, 2, WII_BTN_RIGHT }, /* E -> I                */
    { 1955, 2, WII_BTN_RIGHT }, { 1960, 2, WII_BTN_RIGHT },
    { 1965, 2, WII_BTN_RIGHT },
    { 1970, 2, WII_BTN_ACCEPT },                            /* i                     */
    { 1975, 2, WII_BTN_LEFT }, { 1980, 2, WII_BTN_LEFT },   /* I -> R                */
    { 1985, 2, WII_BTN_LEFT }, { 1990, 2, WII_BTN_LEFT },
    { 1995, 2, WII_BTN_ACCEPT },                            /* r                     */
    { 2010, 2, WII_BTN_BACK },                              /* keyboard away         */
    { 2030, 4, WII_BTN_ACCEPT },                            /* Enter: DIR            */
};
#elif defined(GEMU_WII_AUTOTEST_SCRIPT_IBM5150CFG)
/*
 * A saved IBM PC 5150 (make AUTOTEST_SCRIPT=ibm5150cfg; tools/run-dolphin.sh
 * --script=ibm5150cfg roms/ibm5150 DOS330-1.IMG HD10.IMG, a 10 MB fixed
 * disk image): Create new..., 320K, MDA with an amber monitor, DOS in A:,
 * the fixed disk as C:, the mouse on COM2, snapshot on; Save, named "q" on
 * the keyboard; + on it in the list, Memory down to 256K, Save; then
 * start it (DOS boots from A:).  The file is sd/gemu/machines/ibm5150.ini.
 * Freeze points: 330 settings page, 385 keyboard, 420 list with the saved
 * machine, 470 its settings again, 510 list (saved: 256K), 2700 DOS's date
 * prompt in amber.
 */
static const struct { int frame, len; uint32_t btn; } autotest_script[] = {
    {  20, 2, WII_BTN_DOWN }, {  30, 2, WII_BTN_DOWN },     /* home: -> IBM PC 5150  */
    {  50, 2, WII_BTN_ACCEPT },                             /* disk list             */
    {  80, 2, WII_BTN_DOWN }, {  90, 2, WII_BTN_ACCEPT },   /* Create new...         */
    { 125, 2, WII_BTN_DOWN },                               /* Memory                */
    { 130, 2, WII_BTN_RIGHT },                              /* 256K -> 320K          */
    { 140, 2, WII_BTN_DOWN }, { 145, 2, WII_BTN_RIGHT },    /* Video card: MDA       */
    { 155, 2, WII_BTN_DOWN }, { 160, 2, WII_BTN_RIGHT },    /* Monitor: Amber        */
    { 170, 2, WII_BTN_DOWN }, { 175, 2, WII_BTN_DOWN },     /* Disk in A:            */
    { 180, 2, WII_BTN_ACCEPT },                             /* the diskettes         */
    { 200, 2, WII_BTN_DOWN }, { 210, 2, WII_BTN_ACCEPT },   /* DOS330-1.IMG          */
    { 230, 2, WII_BTN_DOWN }, { 235, 2, WII_BTN_DOWN },     /* Fixed disk C:         */
    { 240, 2, WII_BTN_ACCEPT },                             /* the fixed disks       */
    { 260, 2, WII_BTN_DOWN }, { 270, 2, WII_BTN_ACCEPT },   /* HD10.IMG              */
    { 290, 2, WII_BTN_DOWN }, { 295, 2, WII_BTN_DOWN },     /* (D:) Mouse            */
    { 300, 2, WII_BTN_RIGHT },                              /* COM1 -> COM2          */
    { 310, 2, WII_BTN_DOWN }, { 315, 2, WII_BTN_RIGHT },    /* Snapshot: On          */
    { 340, 2, WII_BTN_DOWN }, { 350, 2, WII_BTN_ACCEPT },   /* Save: the keyboard    */
    { 380, 2, WII_BTN_ACCEPT },                             /* q                     */
    { 390, 2, WII_BTN_PLUS },                               /* + : done, saved       */
    { 430, 2, WII_BTN_DOWN }, { 440, 2, WII_BTN_PLUS },     /* + : its settings      */
    { 455, 2, WII_BTN_DOWN },                               /* Memory                */
    { 460, 2, WII_BTN_LEFT },                               /* 320K -> 256K          */
    { 475, 2, WII_BTN_UP }, { 480, 2, WII_BTN_UP },         /* Name                  */
    { 485, 2, WII_BTN_UP }, { 490, 2, WII_BTN_UP },         /* wrap: Delete, Save    */
    { 495, 2, WII_BTN_ACCEPT },                             /* saved                 */
    { 520, 2, WII_BTN_ACCEPT },                             /* start it              */
};
#elif defined(GEMU_WII_AUTOTEST_SCRIPT_IBM5150WIN)
/*
 * The mouse in Windows 1.01 (make AUTOTEST_SCRIPT=ibm5150win;
 * tools/run-dolphin.sh --script=ibm5150win roms/ibm5150 WIN101.IMG, a 10 MB
 * fixed disk with Windows 1.01 set up for a Hercules card, which an
 * AUTOEXEC.BAT starts).  Wii only: it saves a machine with 544K, Hercules
 * and the disk as C:, and starts it.  Then the Wii Remote points at the
 * middle, sweeps up and off past the top left corner (the cursor is pinned
 * there), comes back and points at File, A held: the File menu; then the
 * C stick tilted a little takes the cursor right to View, R held: its menu.
 * Freeze points: 330 list with the saved machine, 3000 Windows, 3790 cursor
 * in the corner, 3960 File menu, 4120 View menu.
 */
static const struct { int frame, len; uint32_t btn; } autotest_script[] = {
    {  20, 2, WII_BTN_DOWN }, {  30, 2, WII_BTN_DOWN },     /* home: -> IBM PC 5150  */
    {  50, 2, WII_BTN_ACCEPT },                             /* disk list             */
    {  80, 2, WII_BTN_DOWN }, {  90, 2, WII_BTN_ACCEPT },   /* Create new...         */
    { 125, 2, WII_BTN_DOWN },                               /* Memory                */
    { 130, 2, WII_BTN_RIGHT }, { 135, 2, WII_BTN_RIGHT },   /* 256K -> 544K          */
    { 140, 2, WII_BTN_RIGHT }, { 145, 2, WII_BTN_RIGHT },
    { 150, 2, WII_BTN_RIGHT },
    { 158, 2, WII_BTN_DOWN },                               /* Video card            */
    { 161, 2, WII_BTN_RIGHT }, { 164, 2, WII_BTN_RIGHT },   /* Hercules (its Windows */
                                                            /* is set up for one)    */
    { 167, 2, WII_BTN_DOWN }, { 170, 2, WII_BTN_DOWN },     /* Fixed disk C:         */
    { 173, 2, WII_BTN_DOWN }, { 176, 2, WII_BTN_DOWN },
    { 179, 2, WII_BTN_DOWN },
    { 185, 2, WII_BTN_ACCEPT },                             /* the fixed disks       */
    { 205, 2, WII_BTN_DOWN }, { 215, 2, WII_BTN_ACCEPT },   /* WIN101.IMG            */
    { 235, 2, WII_BTN_DOWN }, { 240, 2, WII_BTN_DOWN },     /* D:, Mouse,            */
    { 245, 2, WII_BTN_DOWN }, { 250, 2, WII_BTN_DOWN },     /* Snapshot, Save        */
    { 255, 2, WII_BTN_ACCEPT },                             /* the keyboard          */
    { 285, 2, WII_BTN_ACCEPT },                             /* q                     */
    { 295, 2, WII_BTN_PLUS },                               /* + : done, saved       */
    { 335, 2, WII_BTN_DOWN },                               /* q                     */
    { 345, 2, WII_BTN_ACCEPT },                             /* start it              */
    { 3890, 100, WII_BTN_X },                               /* Wii Remote A held: File menu */
};
#define AUTOTEST_POINTER
#define IR_OFF (-9999)
/* The Wii Remote: from frame on it points at x, y (IR_OFF: away from the
 * screen), moving straight to the next entry's spot by its frame. */
static const struct { int frame, x, y; } autotest_ir[] = {
    { 0, IR_OFF, 0 },
    { 3700, 320, 240 },          /* points at the middle,                   */
    { 3760, -40, -40 },          /* sweeps up and left past the corner,     */
    { 3770, IR_OFF, 0 },         /* off the screen (the cursor pinned there) */
    { 3800, 2, 2 },              /* back in at the corner                   */
    { 3860, 22, 30 },            /* to File (picture 25, 22)                 */
    { 4000, 22, 30 },
};
/* The C stick, held at cx, cy for len frames from frame, R with it if r. */
static const struct { int frame, len, cx, cy; bool r; } autotest_cstick[] = {
    { 0, 0, 0, 0, false },
    { 4000, 58, 35, 0, false },  /* a little right: a pixel a frame, to View */
    { 4070, 100, 0, 0, true },   /* R held: the View menu                    */
};
#elif defined(GEMU_WII_AUTOTEST_NETPLAY)
/*
 * Netplay (make AUTOTEST_NETPLAY=1; tools/run-dolphin.sh --netplay=HOST:PORT,
 * which puts that server in netplay.ini): load smb.nes, HOME > Netplay >
 * Connect..., the recent server, Create Game, say "hi" (the on-screen
 * keyboard), and Start a few seconds later (someone joins meanwhile, e.g.
 * GEMU on the PC); then press Start and run right, jumping, as player 1;
 * open the lobby and close it again.
 * Freeze points: 300 connect page, 580 lobby, 700 keyboard, 860 game room,
 * 1000 playing, 2380 lobby in game.
 */
static const struct { int frame, len; uint32_t btn; } autotest_script[] = {
    {  20, 2, WII_BTN_DOWN }, {  30, 2, WII_BTN_DOWN },     /* home: -> NES          */
    {  40, 2, WII_BTN_DOWN },
    {  50, 2, WII_BTN_ACCEPT },                             /* ROM list              */
    {  80, 2, WII_BTN_DOWN }, {  90, 2, WII_BTN_ACCEPT },   /* 2nd entry: smb.nes    */
    { 150, 2, WII_BTN_PAUSE },                              /* HOME                  */
    { 170, 2, WII_BTN_LEFT }, { 180, 2, WII_BTN_LEFT },     /* wrap: Help, Netplay   */
    { 200, 2, WII_BTN_ACCEPT },                             /* Connect...            */
    { 260, 2, WII_BTN_DOWN }, { 270, 2, WII_BTN_DOWN }, { 280, 2, WII_BTN_DOWN },
    { 420, 2, WII_BTN_ACCEPT },                             /* the recent server     */
    { 620, 2, WII_BTN_ACCEPT },                             /* Create Game           */
    { 660, 2, WII_BTN_PLUS },                               /* + : chat keyboard     */
    { 670, 2, WII_BTN_DOWN }, { 675, 2, WII_BTN_RIGHT }, { 678, 2, WII_BTN_RIGHT },
    { 681, 2, WII_BTN_RIGHT }, { 684, 2, WII_BTN_RIGHT }, { 687, 2, WII_BTN_RIGHT },
    { 690, 2, WII_BTN_ACCEPT },                             /* h                     */
    { 695, 2, WII_BTN_UP }, { 700, 2, WII_BTN_RIGHT }, { 703, 2, WII_BTN_RIGHT },
    { 706, 2, WII_BTN_ACCEPT },                             /* i                     */
    { 720, 2, WII_BTN_PLUS },                               /* + : send              */
    { 900, 2, WII_BTN_ACCEPT },                             /* Start the game        */
    { 1150, 4, WII_BTN_PLUS },                              /* + : Start             */
    { 1400, 600, WII_BTN_RIGHT | WII_BTN_BACK },            /* run right (B held)... */
    { 1440, 20, WII_BTN_ACCEPT }, { 1540, 20, WII_BTN_ACCEPT }, /* ...jumping (A)   */
    { 1640, 20, WII_BTN_ACCEPT }, { 1740, 20, WII_BTN_ACCEPT },
    { 1840, 20, WII_BTN_ACCEPT }, { 1940, 20, WII_BTN_ACCEPT },
    { 2300, 2, WII_BTN_PAUSE },                             /* HOME                  */
    { 2310, 2, WII_BTN_LEFT }, { 2320, 2, WII_BTN_LEFT },   /* -> Netplay            */
    { 2330, 2, WII_BTN_ACCEPT },                            /* Lobby... (Connect... is off) */
    { 2400, 2, WII_BTN_BACK },                              /* back to the game      */
};
#else
static const struct { int frame, len; uint32_t btn; } autotest_script[] = {
    {  24, 2, WII_BTN_DOWN },                               /* home: -> CHIP-8       */
    {  30, 2, WII_BTN_ACCEPT },                             /* pick CHIP-8           */
    {  60, 2, WII_BTN_ACCEPT },                             /* run built-in demo     */
    { 150, 2, WII_BTN_KEYPAD }, { 250, 2, WII_BTN_KEYPAD }, /* keypad focus on / off */
    { 300, 60, WII_BTN_RIGHT },                             /* steer right (key 6)   */
    { 420, 2, WII_BTN_PAUSE },                              /* HOME: Machine menu    */
    { 450, 2, WII_BTN_DOWN }, { 470, 2, WII_BTN_DOWN },     /* -> Speed              */
    { 490, 2, WII_BTN_RIGHT },                              /* open submenu (on 30)  */
    { 505, 2, WII_BTN_DOWN },                               /* -> 40                 */
    { 525, 2, WII_BTN_ACCEPT },                             /* choose, menu closes   */
    { 600, 2, WII_BTN_PAUSE }, { 630, 2, WII_BTN_UP },      /* wrap to Exit...       */
    { 650, 2, WII_BTN_UP },                                 /* -> Back to ROM list   */
    { 680, 2, WII_BTN_ACCEPT },
    { 720, 2, WII_BTN_DOWN }, { 740, 2, WII_BTN_DOWN },
    { 760, 2, WII_BTN_ACCEPT },                             /* run bounce.ch8        */
    { 820, 2, WII_BTN_PAUSE }, { 830, 2, WII_BTN_LEFT },    /* wrap to Help          */
    { 840, 2, WII_BTN_ACCEPT },                             /* About GEMU            */
    { 860, 2, WII_BTN_ACCEPT },                             /* Close                 */
    { 870, 2, WII_BTN_PAUSE }, { 880, 2, WII_BTN_ACCEPT },  /* Machine > Pause       */
    { 900, 2, WII_BTN_PAUSE }, { 930, 2, WII_BTN_UP }, { 950, 2, WII_BTN_UP },
    { 970, 2, WII_BTN_ACCEPT },                             /* back to ROM list      */
    { 1000, 2, WII_BTN_DOWN }, { 1020, 2, WII_BTN_ACCEPT }, /* broken.8o -> error    */
    { 1060, 2, WII_BTN_BACK },                              /* B: back to home       */
    /* Atari 2600 */
    { 1080, 2, WII_BTN_UP }, { 1100, 2, WII_BTN_ACCEPT },   /* home: Atari 2600      */
    { 1130, 2, WII_BTN_ACCEPT },                            /* built-in test cart    */
    { 1220, 60, WII_BTN_RIGHT },                            /* joystick: scroll      */
    { 1300, 60, WII_BTN_ACCEPT },                           /* fire: tone            */
    { 1400, 4, WII_BTN_PLUS },                              /* + : Game Reset        */
    { 1450, 2, WII_BTN_PAUSE },                             /* HOME                  */
    { 1460, 2, WII_BTN_LEFT }, { 1465, 2, WII_BTN_LEFT },   /* wrap: Help, Video...  */
    { 1470, 2, WII_BTN_LEFT },                              /* ... -> Console        */
    { 1490, 2, WII_BTN_DOWN }, { 1500, 2, WII_BTN_DOWN }, { 1510, 2, WII_BTN_DOWN },
    { 1520, 2, WII_BTN_ACCEPT },                            /* B&W                   */
    { 1600, 2, WII_BTN_PAUSE }, { 1610, 2, WII_BTN_LEFT },  /* HOME, wrap to Help... */
    { 1620, 2, WII_BTN_LEFT },                              /* ... -> Video          */
    { 1640, 2, WII_BTN_RIGHT },                             /* Palette submenu       */
    { 1660, 2, WII_BTN_BACK },                              /* back to Video         */
    { 1665, 2, WII_BTN_DOWN }, { 1670, 2, WII_BTN_ACCEPT }, /* Phosphor on           */
    { 1700, 2, WII_BTN_PAUSE }, { 1710, 2, WII_BTN_UP }, { 1720, 2, WII_BTN_UP },
    { 1730, 2, WII_BTN_ACCEPT },                            /* back to ROM list      */
    { 1760, 2, WII_BTN_DOWN }, { 1770, 2, WII_BTN_ACCEPT }, /* broken.a26 -> error   */
    { 1820, 2, WII_BTN_BACK },                              /* home                  */
    /* NES (smb.nes if staged: run-dolphin.sh --autotest roms/nes/smb.nes) */
    { 1850, 2, WII_BTN_DOWN }, { 1860, 2, WII_BTN_DOWN },   /* home: -> NES          */
    { 1870, 2, WII_BTN_DOWN },
    { 1880, 2, WII_BTN_ACCEPT },                            /* ROM list              */
    { 1910, 2, WII_BTN_DOWN }, { 1920, 2, WII_BTN_ACCEPT }, /* 2nd entry: smb.nes    */
    { 2050, 4, WII_BTN_PLUS },                              /* + : Start             */
    { 2300, 500, WII_BTN_RIGHT | WII_BTN_BACK },            /* run right (B held)... */
    { 2340, 20, WII_BTN_ACCEPT }, { 2420, 20, WII_BTN_ACCEPT }, /* ...jumping (A)   */
    { 2500, 20, WII_BTN_ACCEPT }, { 2580, 20, WII_BTN_ACCEPT },
    { 2660, 20, WII_BTN_ACCEPT }, { 2740, 20, WII_BTN_ACCEPT },
    { 2850, 2, WII_BTN_PAUSE },                             /* HOME                  */
    { 2860, 2, WII_BTN_LEFT }, { 2870, 2, WII_BTN_LEFT },   /* wrap: Help, Video     */
    { 2890, 2, WII_BTN_RIGHT },                             /* Picture (on TV shape) */
    { 2900, 2, WII_BTN_DOWN }, { 2910, 2, WII_BTN_ACCEPT }, /* Square pixels         */
    { 3000, 2, WII_BTN_PAUSE }, { 3010, 2, WII_BTN_UP }, { 3020, 2, WII_BTN_UP },
    { 3030, 2, WII_BTN_ACCEPT },                            /* back to ROM list      */
    { 3060, 2, WII_BTN_UP }, { 3070, 2, WII_BTN_ACCEPT },   /* broken.nes -> error   */
    { 3110, 2, WII_BTN_BACK },                              /* home                  */
};
#endif

/* AUTOTEST=N stops the script at poll N, freezing the app in that state. */
#if GEMU_WII_AUTOTEST > 1
#  define AUTOTEST_STOP GEMU_WII_AUTOTEST
#else
#  define AUTOTEST_STOP 0x7FFFFFFF
#endif

static int autotest_frame;

bool wii_autotest_frozen(void) { return autotest_frame >= AUTOTEST_STOP; }

/* Logical button -> what a sideways Wii Remote (GameCube: a GC pad) sends. */
static uint32_t to_raw(uint32_t b)
{
    static const struct { uint32_t btn, raw; } map[] = {
#ifdef HW_RVL
        { WII_BTN_UP,     WPAD_BUTTON_RIGHT }, { WII_BTN_DOWN,  WPAD_BUTTON_LEFT },
        { WII_BTN_LEFT,   WPAD_BUTTON_UP },    { WII_BTN_RIGHT, WPAD_BUTTON_DOWN },
        { WII_BTN_ACCEPT, WPAD_BUTTON_2 },     { WII_BTN_BACK,  WPAD_BUTTON_1 },
        { WII_BTN_X,      WPAD_BUTTON_A },     { WII_BTN_Y,     WPAD_BUTTON_B },
        { WII_BTN_KEYPAD, WPAD_BUTTON_MINUS }, { WII_BTN_PAUSE, WPAD_BUTTON_HOME },
        { WII_BTN_MINUS,  WPAD_BUTTON_MINUS }, { WII_BTN_PLUS,  WPAD_BUTTON_PLUS },
#else
        { WII_BTN_UP,     PAD_BUTTON_UP },     { WII_BTN_DOWN,  PAD_BUTTON_DOWN },
        { WII_BTN_LEFT,   PAD_BUTTON_LEFT },   { WII_BTN_RIGHT, PAD_BUTTON_RIGHT },
        { WII_BTN_ACCEPT, PAD_BUTTON_A },      { WII_BTN_BACK,  PAD_BUTTON_B },
        { WII_BTN_X,      PAD_BUTTON_X },      { WII_BTN_Y,     PAD_BUTTON_Y },
        { WII_BTN_KEYPAD, PAD_TRIGGER_Z },     { WII_BTN_PAUSE, PAD_BUTTON_START },
        { WII_BTN_MINUS,  PAD_BUTTON_Y },      { WII_BTN_PLUS,  PAD_BUTTON_X },
#endif
    };
    uint32_t w = 0;
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
        if (b & map[i].btn) w |= map[i].raw;
    return w;
}

static uint32_t script_buttons(void)
{
    /* Once stopped, keep holding what was held at the stop frame, so the
     * frozen picture shows it (held buttons never make new presses). */
    static uint32_t last;
    int frame = autotest_frame;
    if (frame >= AUTOTEST_STOP) return last;
    uint32_t b = 0;
    for (size_t i = 0; i < sizeof(autotest_script) / sizeof(autotest_script[0]); i++)
        if (frame >= autotest_script[i].frame &&
            frame <  autotest_script[i].frame + autotest_script[i].len)
            b |= autotest_script[i].btn;
    autotest_frame++;
    return last = b;
}

static uint32_t script_buttons_last(void)
{
    int frame = autotest_frame - 1;
    if (frame < 0) return 0;
    if (frame >= AUTOTEST_STOP) frame = AUTOTEST_STOP - 1;
    uint32_t b = 0;
    for (size_t i = 0; i < sizeof(autotest_script) / sizeof(autotest_script[0]); i++)
        if (frame >= autotest_script[i].frame &&
            frame <  autotest_script[i].frame + autotest_script[i].len)
            b |= autotest_script[i].btn;
    return b;
}

uint32_t wii_autotest_pad(void) { return to_raw(script_buttons()); }

uint32_t wii_autotest_held(void) { return to_raw(script_buttons_last()); }

#ifdef AUTOTEST_POINTER
/* The frame wii_autotest_pad() last gave, held from the stop on. */
static int pointer_frame(void)
{
    int f = autotest_frame - 1;
    return f >= AUTOTEST_STOP ? AUTOTEST_STOP - 1 : f;
}
#endif

bool wii_autotest_ir(int *x, int *y)
{
#ifdef AUTOTEST_POINTER
    int f = pointer_frame();
    const int n = (int)(sizeof(autotest_ir) / sizeof(autotest_ir[0]));
    for (int i = n - 1; i >= 0; i--) {
        if (f < autotest_ir[i].frame) continue;
        if (autotest_ir[i].x == IR_OFF) return false;
        *x = autotest_ir[i].x; *y = autotest_ir[i].y;
        if (i + 1 < n && autotest_ir[i + 1].x != IR_OFF) {      /* on the way to the next */
            int t = f - autotest_ir[i].frame, len = autotest_ir[i + 1].frame - autotest_ir[i].frame;
            *x += (autotest_ir[i + 1].x - autotest_ir[i].x) * t / len;
            *y += (autotest_ir[i + 1].y - autotest_ir[i].y) * t / len;
        }
        return true;
    }
#else
    (void)x; (void)y;
#endif
    return false;
}

void wii_autotest_cstick(int *cx, int *cy, bool *r)
{
#ifdef AUTOTEST_POINTER
    int f = pointer_frame();
    for (size_t i = 0; i < sizeof(autotest_cstick) / sizeof(autotest_cstick[0]); i++)
        if (f >= autotest_cstick[i].frame && f < autotest_cstick[i].frame + autotest_cstick[i].len) {
            *cx = autotest_cstick[i].cx; *cy = autotest_cstick[i].cy;
            if (autotest_cstick[i].r) *r = true;
        }
#else
    (void)cx; (void)cy; (void)r;
#endif
}
