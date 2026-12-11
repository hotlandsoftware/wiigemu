# GEMU for Wii - summary

Homebrew Channel port of GEMU. One `gemu.dol`; machine families are compiled
in with `make TARGETS="..."` (-> `HAVE_<FAMILY>`), like upstream's
`configure --target-list`. Currently: `chip8`, `mos` (Atari 2600, NES),
`x86` (IBM 5150).

---

## Build / run

```
source /etc/profile.d/devkit-env.sh
make                       # gemu.dol      make package -> dist/apps/gemu/
tools/run-dolphin.sh       # build + start Dolphin (repo-local profile .dolphin/, SD from sd/)
tools/run-dolphin.sh --autotest[=N]   # scripted run, frame -> build-autotest/dolphin/last-frame.png
tools/run-dolphin.sh --script=ibm5150 --autotest=N roms/ibm5150   # the 5150's own script
tools/run-dolphin.sh --script=ibm5150cfg --autotest=N roms/ibm5150 DOS330-1.IMG HD10.IMG
                           # a saved 5150: create, save, edit, start (HD10.IMG: 10653696 zero bytes)
tools/run-dolphin.sh --script=ibm5150win --autotest=N roms/ibm5150 WIN101.IMG
                           # the mouse in Windows 1.01: Wii Remote, then C stick + R (Wii only:
                           # it saves a 544K Hercules machine; WIN101.IMG = the user's hd.img
                           # with an AUTOEXEC.BAT running \WINDOWS\WIN)
make check-upstream GEMU=../gemu      # verbatim files still identical to upstream?
make test-x86 GEMU=../gemu            # 5150 bit-exact vs upstream (host gcc; MSYS2 MINGW64)
```
On Windows: MSYS2 with devkitPro (tools/install-devkitpro.sh), and
tools\run-dolphin.cmd from PowerShell.  GameCube autotests dump no frames in
this Dolphin (also before the 5150; not investigated).

Verify UI/emulation changes with `--autotest=N` and read the saved frame:
the script (tests/autotest_wii.c) is in input polls, one per video frame;
with N the machine freezes at poll N and CPU registers are drawn on screen.

---

## GameCube build

`make PLATFORM=gc` -> `gemu-gc.dol` from the same sources (`HW_DOL`; Wii-only
code is under `#ifdef HW_RVL`): GC pads only, no power-off, "Exit (reset)",
4:3 always.  ROMs from `sp2:` (SD2SP2), `carda:`/`cardb:` (SD Gecko), in
`gemu/<machine>/` or `roms/<machine>/` (`wii_rom_dirs` in core/src/wii.c).
`make PLATFORM=gc package` -> `dist/gamecube/gemu.dol` (boot it from Swiss).
Dolphin has no GC SD adapter, so `tools/run-dolphin.sh --gc` bakes the staged
SD tree into the DOL (`EMBED=dir`, read-only `embed:` device,
core/src/embed_fs.c + tools/pack_embed.py).  Dolphin runs GC code at the
GC's 486 MHz, so the overlay timings are the real GC's.  NES: heavy scenes
can exceed a vblank there; machine_nes.c then runs two frames per pass and
shows one (frame skip), back to 1:1 once the 60-frame max fits.
Note: an AUTOTEST=N frame can look identical to the boot screen (e.g. 1100) -
check the script before suspecting a hang.

---

## Netplay (Wii)

Upstream's Kaillera netplay, verbatim: `core/src/netplay{,_kaillera,_lists}.c`,
`netplay_priv.h`, `gemu/netplay.h`, `gemu/util.h`, `gemu/sha256.h` +
`sha256.c` (UPSTREAM; Wii build only, `GEMU_NETPLAY`).  `core/src/net_wii.c`
supplies what libogc lacks: IPv4 `getaddrinfo`, `select()` over `poll()`
(polled with timeout 0 every 2 ms - Dolphin's poll timeout waits for the
next packet, which starved the session thread's keepalives), the config
dir (`sd:/gemu/netplay.ini`), a no-op `gemu_monitor_printf`.  Gotchas:
libogc's `network.h` fd_set clashes with newlib's (kept out of those
files); `net_init()` doesn't call `socInit()` (only `if_config` does), so
`socket()` failed with ENODEV until `netplay_wii.c` called it; `htons` is in
`arpa/inet.h` (force-included for the netplay objects).
`core/src/netplay_wii.c`: one session for the run (stays connected across
ROMs), the Netplay screen (connect / lobby / room pages, on-screen keyboard,
which closes if the session moves on - a game starting mustn't wait for
someone's chat), the Netplay menu, in-game notices.  NES side
(`machine_nes.c`, `np_*`) follows upstream's: power-on snapshot (taken
before the battery load), own game kept aside and restored, lockstep
`netplay_frame` per frame, reset through the session, `netplay_sync_hash`
every 300 frames.  The lobby name must match upstream's exactly, so it hashes
upstream's *default* controller config (port 1 controller, port 2 empty)
and the game is played that way (port 2 gets a controller when there's a
player 2, as upstream does) - "smb [e447318b]" on both.
Testing: `tools/kaillera_test_server.py` (local server; logs sync hashes and
readiness) + `tools/run-dolphin.sh --netplay=HOST:PORT roms/nes/smb.nes`
(`make AUTOTEST_NETPLAY=1` script: connect to the netplay.ini server,
create, chat, start, play, lobby) with headless desktop GEMU joining via its
telnet monitor (`-display none -monitor telnet:...`; `-monitor stdio` doesn't
read a pipe).  Autotest builds don't fetch the public server lists.

---

## Upstream files - do not edit

Files sit at the same paths as in upstream GEMU (its `hardware/device/
{controller,storage,cart}/`, `hardware/{mos,machine/mos}/{a2600,nes}/`,
`window/` layout), and the include path is upstream configure's `inc_dirs`.
Copied verbatim from GEMU, listed in `UPSTREAM` in the Makefile;
`make check-upstream GEMU=../gemu` checks them (line endings ignored):
`core/include/gemu/{tcg,display,monitor,menu,gemu,audio_out,...}.h`,
`core/src/{tcg,menu}.c`, `cpu/chip8/*`, `vga/x86/cgafont8x8.*`,
`vga/multi/vgafont16.*`, for the 2600 `cpu/mos/mos6502.*`, `vga/mos/tia.*`,
`audio/tia_sound.*`, `hardware/device/controller/m6532.*`,
`hardware/{mos,machine/mos}/a2600/a2600_cart.*`, `hardware/mos/a2600/atari2600.h`;
for the NES `audio/apu2a03.*`, `hardware/{mos,machine/mos}/nes/nes_pins.*`,
`hardware/device/storage/fds.h`, `window/hex_editor.h`. Fix bugs upstream and re-copy.
`PATCHED` (`vga/mos/rp2c02.*`; for the 5150 `core/src/dev/space.c`,
`core/src/drive.c`, `core/include/gemu/dev/u128.h`, `vga/x86/{cga,mda}.c` -
see Machine notes) carry marked "GEMU for Wii" changes;
check-upstream counts their changed lines.  `FROZEN`
(`hardware/mos/mos6502cfg.h`, `hardware/mos/nes/nes.h`,
`hardware/device/cart/nes_boards.{c,h}`) are upstream's at 3b87d8bf4274, from
before its NES moved to `cart/nes_cart.h` and `-M` machine options; the Wii
NES core is built on them, so only their `#include` paths follow upstream.
Upstream's sound chips queue to `gemu/audio_out.h`, implemented on ASND by
`core/src/audio_out_wii.c` (Wii extras - chunk size, playback speed - in
`gemu/audio_wii.h`); `compat/SDL2/SDL.h` is empty, for the `<SDL2/SDL.h>`
upstream's tia_sound.h / apu2a03.h still include.
Wii-specific code goes in `*_wii.c` / `*_wii.h`, `hardware/machine/`, `src/`.

---

## Layers

- `core/src/*_wii.c` - platform: `wii_video_*` (8-bit palette canvas ->
  YUYV XFB, CGA-font text, vsync flip), `wii_input_*` (logical `WII_BTN_*`
  merged from Wii Remote / Classic / GC; `game` = sideways layout; buttons
  held across a menu<->game switch are masked until released),
  `wii_audio_beep()`.
- `core/src/wii.c`, `gemu/wii.h` - `WiiMachine` descriptor, `wii_init()`,
  `wii_set_error()` (shown by the browser), `wii_request_exit()` /
  `wii_take_exit()` (how a void run loop reports why it stopped),
  `wii_system_exit_requested()` (power/reset buttons; check in every loop).
- `core/src/menu_wii.c` - `wii_list_*` full-screen lists (home screen, ROM browser);
  header is `pre` + gold "GEMU" + `post`.  `wii_page_*` 8x16-font pages
  (title bar, footer) and `wii_keyboard()`, the on-screen text keyboard
  (Netplay's name/server/chat, saved machines' names).
- `core/src/machines_wii.c` (`gemu/machines_wii.h`) - saved machines: a
  `WiiMachine.config` (`WiiMachineConfig`: a settings struct, its fields -
  CHOICE, hidden when there's one choice, e.g. the 5150's CPU; FILE, picked
  from the machine's folders - `from_ini`/`to_ini`, `run`) gets "Create
  new..." and its saved machines in the ROM browser (A runs, + edits /
  deletes).  Files are upstream's Machine Manager ones
  (`machine_manager_gtk.c`: `~/.gemu/machines/<id>.ini`), here
  `<storage>/gemu/machines/<id>.ini`, same GKeyFile syntax (escapes, `;`
  lists; host-checked against GLib), unknown keys kept; a disk path that
  isn't there is looked for by file name in the machine's folders (a file
  from the PC).
- `core/src/menubar_wii.c` - HOME menu bar: upstream's `gemu/menu.h` model
  drawn and navigated like upstream `gemu_menubar_sdl.c` (8x16 VGA font,
  same colours/metrics, About box). Standard bar Machine/Input/Help, built
  fresh on each open; machines add items through `WiiMenubarHooks`
  (`machine_items`, `input_items`, `reset`, `draw_frame`).
- `core/src/browser_wii.c` - ROM browser per machine: `sd|usb:/gemu|roms/<name>/`
  + app dir, filtered by `WiiMachine.extensions`, built-in entry pinned,
  then "Create new..." and saved machines (`WiiMachine.config`); - rescans.
- `src/main.c` - registry of `WiiMachine`s; home screen ("Welcome to GEMU!",
  the machine list, sorted by description, always shown); B in a ROM browser returns to it; argv[1] direct boot.

---

## Adding a machine family

1. Copy the upstream CPU / device sources verbatim to the same paths; add
   them to the family block and `UPSTREAM` in the Makefile.
2. `hardware/machine/<fam>/machine_<name>.c`: implement the upstream
   machine API (`<fam>_machine_create/_run/_destroy` from the CPU header)
   on the Wii backends. Run loop: `wii_input_poll(true)`, check
   `wii_system_exit_requested()`, HOME -> `wii_menubar_open()` (skip guest
   frames while `wii_menubar_paused()`), pace guest
   frames with `gettime()` (video may be 50 Hz), draw, `wii_video_present()`.
   Leave with `wii_request_exit()`; report load errors with `wii_set_error()`.
3. `src/<fam>_setup.c`: build the upstream config struct with upstream's
   defaults, call the machine API, `return wii_take_exit();`, and export
   `const WiiMachine <fam>_wii_machine`.
4. Register it in `src/main.c` under `#ifdef HAVE_<FAM>`; add a
   `machine_for()` case in `tools/run-dolphin.sh`.
5. Machine data in `data/machine/<fam>/` is embedded via the Makefile's
   `DATA` list (`foo.8o` -> `foo_8o[]`, `foo_8o_size`, `#include "foo_8o.h"`).

---

## Machine notes

- Atari 2600 (`hardware/machine/mos/machine_atari2600.c`, setup in
  `src/mos_setup.c`): upstream's memory map / WSYNC / ports / window /
  palettes; built-in test cart from `tools/make_a26_testcart.py`. Paced by
  the audio queue (`AUDIO_TARGET`), up to 3 frames per pass. Menus via the
  `menus` hook: Console, Video; jacks under Input. Machine palette lives at
  128..255 in the video layer (`WII_COL_MACHINE`); phosphor is a video-layer
  blend. Input: `WiiInput.port[0/1]` = left/right joystick,
  `WII_BTN_PLUS/MINUS` = Game Reset / Select.
- Performance (Dolphin, Wii time; budget 16.7 ms/frame): Ms. Pac-Man in play
  ~9.0 ms emulation + 1.2 draw + 1.8 convert, 1 frame per vblank, 60 fps,
  ~6.5 ms idle (was 23.5 ms emulation and 20-34 fps). Exact speed-ups:
  lazy TIA + cart fast paths (2K/4K, F8/F6/F4 w/o SC) in `a2600_bus.c`;
  batched sound (`tia_sound_run`), quiet-HBLANK skip (`hblank_span`) and
  idle spans (`idle_span`/`run_idle`) in tia.c, which also cover objects
  drawing nothing (blank GRPx, missile/ball off: `drawing_shows`,
  `*_skip`) and HBLANK during HMOVE (jumps between movement clocks); 4-pixel
  paths in `wii_video_present` and the blit; -O3 inlining for `HOT_SRCS`.
  While the game runs it draws straight to the XFB (`draw_direct`, one YUYV
  word pair per TIA pixel; canvas path for menu / pause / phosphor), and
  paces with the NES's frame skip. GameCube (Dolphin) Pitfall: 15.9 ms
  emulation + 4.2 draw/convert, 40 fps -> 12.0 + 1.0 ms, 60 fps. The TIA /
  sound speed-ups are upstream's now (verbatim); `make test-a26` checks the
  lazy bus (`hardware/machine/mos/a2600/a2600_bus.c`) against upstream's eager
  one (add ROMs to roms/atari2600/ or A26_ROMS=...).
- Pacing (`frames_wanted`): 1 frame per vblank; 2 when the audio queue is
  under one ASND buffer, 0 when > ~4 frames ahead. The ASND shim refills
  1024-sample buffers (longer than ASND's ~21 ms mixing pass) only when
  `ASND_TestVoiceBufferReady`; shorter buffers made the voice starve, which
  throttled the audio-paced emulation to ~34 fps with gaps in the sound.
- The autotest overlay (2600, NES) shows emu/draw/convert, 60-frame avg/max,
  fps, loop/present time, frames per loop, audio queue and underruns (NES:
  also PPU and APU time).
- NES (`hardware/machine/mos/machine_nes.c`, UI; `hardware/machine/mos/nes/
  nes_core.c`, emulation): `nes_core.c` is upstream machine_nes.c's emulation
  (at 3b87d8bf4274) minus FDS / VS. System /
  Zapper / R.O.B. / Lua / Game Genie / cartridge-pin faults / monitor.
  `make test-nes` builds upstream's machine_nes.c at `NES_REF_REV` (git
  archive from $(GEMU) into build-host/) on the host (desktop parts
  stubbed by tests/nes_ref_stubs.c) and checks frames + audio identical
  (ROMs from roms/nes/ or NES_ROMS=..., no spaces in paths). Exact speed-ups:
  lazy PPU sync with deadlines (`ppu_deadline`, `rp2c02_ticks_to_event`: VBlank,
  frame end at dot 339 and 340, mapper dot 260), batched `rp2c02_run` with
  specialized spans, direct CHR windows (`chr_direct`, not MMC2/MMC5), cached
  PRG windows, batched `apu2a03_run`, idle-loop skipping (`skip_idle_loop`:
  a DMA in a pass disqualifies it; never past the frame end). A pending NMI
  from a register write is handed over after exactly one PPU tick, as
  upstream does (AccuracyCoin catches it otherwise). Drawing goes straight
  to the XFB (`wii_video_direct`) unless paused / menu open. Dolphin: SMB
  ~11.3 ms emulation, SMB3 ~12.2 ms, 60 fps (was 35 ms). Battery saves:
  `<rom>.sav` next to the ROM.  Sprites of a span are precomputed into a
  line buffer (`sp[]` in `visible_span`); nametable/attribute/CHR fetches go
  direct when no hook needs them.  Measuring a slow scene: the user's
  Dolphin save state -> `tools/nes_state_from_dolphin.py STATE ROM OUT.nesstate
  [DOL]`, then `tools/run-dolphin.sh --autotest=2040 ROM OUT.nesstate` (the
  autotest build resumes from `<rom>.nesstate`, `load_test_state`). SMB
  World -1 underwater (Bloopers): 15.7 -> 11.8 ms. The user tests the other
  machines themselves: don't rerun 2600 checks for NES-only changes.
- IBM 5150 (`hardware/machine/x86/machine_ibm5150.c`, upstream's, on its core
  machine framework `core/src/dev/`): unlike the NES/2600 the machine file
  isn't rewritten - its own run loop (`ibm5150_run`) runs against Wii
  implementations of the front end: `core/src/gemu_display_wii.c`
  (gemu/gemu_display.h: the picture to the TV - straight into the XFB as
  YUYV unless the on-screen keyboard is up, ARGB colours in palette slots
  128-255 with a pair->YUYV cache; keys by upstream's names from a USB
  keyboard (libwiikeyboard, HID usages), the pads and the on-screen PC
  keyboard (sticky Shift/Ctrl/Alt); the mouse from the IR (A left, B right),
  a USB mouse or the C stick (R/L), in the picture's pixels - pointer_motion:
  the IR's moves 1:1, past an edge / off near one pins the cursor there to
  line them up again (Windows 1.01 doubles packets of 3+ mickeys), the stick
  squared; HOME = menu bar with Drives (the monitor's media list, as
  desktop's Blocks menu) and Machine > Pause -> monitor "stop"),
  `core/src/monitor_wii.c` (no console; keeps media), `src/x86_setup.c` (ROMs
  by SHA-256 via upstream's romdb in gemu/ibm5150/roms/ then gemu/ibm5150/,
  newest BIOS; the chosen image is floppy A: up to 360K, else the fixed disk
  with IBM's adapter; 256K, CGA, two drives, msmouse on COM1 - or a saved
  machine: CPU (8088 only, so not shown), memory 16K-544K (the switches' most), CGA / MDA
  / Hercules and phosphor, 0-2 diskette drives and their disks, fixed disks
  C: and D:, mouse none/COM1/COM2, snapshot; in the file as upstream's
  manager writes an ibm5150: ram, cpu, devices ibm-fixed-disk /
  msmouse[,port=com2], extra -vga ... -snapshot, [media] fda fdb hda hdb,
  [features] passed on as -M), `src/device_types_wii.c`
  (configure's registry table, cut down), `tools/gen_romdb.py`
  (generated/romdb.inc).  `gemu_drive_reset_all()` (drive.c, PATCHED) empties
  the drive table between runs; the GameCube's embed: disks are snapshot=on.
  Speed: upstream's (7849e4b, a3bc97f): the chips caught up in batches
  between port accesses (`catch_up`, `quiet_clocks`), the CPU reading plain
  memory pages directly (`read_page`/`write_page`), the serial mouse polled
  only when it has a byte (`msmouse_rx_ready`), and the picture drawn as
  palette indices (`cga/mda/hercules_render_px`) only when it changed.  The
  Wii backend draws indexed frames straight to the XFB through a pixel-pair
  -> YUYV table (`ipair`, up to 16 colours); since unchanged frames aren't
  sent, overlays (on-screen keyboard, "CPU halted", the menu bar closing)
  are redrawn at the next poll (`redraw_if_needed`).  Dolphin, Wii (budget
  16.7 ms): DOS prompt 7.3 ms machine + 2.9 draw, every frame drawn ->
  3.4 + 0.2, ~7 frames a second drawn (the cursor blink); busiest second of
  the autotest 9.8 + 2.3 -> 5.7 + 1.7.  The autotest overlay is per machine
  frame, gemu_sleep_ms()'s sleeps left out (`wii_slept_us`).  PATCHED:
  space.c (big-endian host; upstream's cga.c / mda.c had the same kind of
  bug, 8-pixel tables built by shifts, mirrored on the Wii, now fixed
  upstream - test-x86 runs on a little-endian host and can't see these,
  only Dolphin can), u128.h divides by
  32-bit digits on 32-bit hosts (the mixer's division; upstream's stream.c
  no longer divides per sample).  `make test-x86` (DOS from floppy and
  fixed disk, keys, mouse; every frame's picture + RAM + registers, every
  sample; X86_EXACT_VGA=mda|hercules for those cards): with GEMU=../gemu it
  checks the Wii patches; with GEMU=<a checkout from before a speed-up>
  (e.g. 27761b6, a `git worktree`) the speed-up.  The test hashes once per
  frame at gemu_display_set_paused (after video_present), keeping the last
  picture sent.  ROMs and DOS: X86_ROMDIR=../gemu/roms/ibm5150
  X86_FLOPPY=../gemu/roms/ibm5150/dos330/DISK01.IMG.  Profiling: build the
  core on the host (the sampler approach - a thread suspending the main
  one, RIP histogram - works where MinGW's gprof doesn't).

## Known upstream CHIP-8 issues (also affect desktop GEMU)

- TB cache is not invalidated on guest stores (`Fx55`, `Fx33`), so
  self-modifying code runs stale translations.
- CALL/RET don't check stack over/underflow.
