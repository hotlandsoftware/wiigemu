# GEMU for Nintendo GameCube/Wii
This is a port of GEMU (Generic EMUlator) for the Nintendo GameCube and Nintendo Wii. GEMU is a multi-machine emulator designed to emulate as many different machines and their peripherals as possible.

Note that not all machines available on GEMU are available on the GameCube or Wii due to the hardware limitations of the consoles. Some machines may require a GameCube controller or Wii Classic controller.

## Building

```
tools/install-devkitpro.sh            # installs needed tools / libraries
source /etc/profile.d/devkit-env.sh
make                                  # makes gemu.dol
make package                          # creates dist/apps/gemu/ for the SD card
make TARGETS="chip8"                  # pick machine families to include (default: all)
```

## Run on Dolphin
```
tools/run-dolphin.sh                  # builds, packages, and start Dolphin
tools/run-dolphin.sh game.ch8 foo.8o  # ...with these ROMs on the SD card
make run                              # ditto as the first line
tools/run-dolphin.sh --hbc            # boot the Homebrew Channel with GEMU on its SD card
```

For `--hbc` to work, Homebrew Channel needs to be installed onto your Dolphin NAND

### Windows

Install [MSYS2](https://www.msys2.org), then in an MSYS2 shell run
`tools/install-devkitpro.sh` once (or use devkitPro's own
[installer](https://github.com/devkitPro/installer/releases)). Then, from
PowerShell or cmd:

```
tools\run-dolphin.cmd                 # same options as run-dolphin.sh
```

or `tools/run-dolphin.sh` from an MSYS2 or Git Bash shell. `Dolphin.exe` is
found on `PATH`, in Program Files, or in `Downloads\dolphin*\Dolphin-x64\`;
anywhere else, set `DOLPHIN=C:\path\to\Dolphin.exe`. Your controller
mappings are read from `%APPDATA%\Dolphin Emulator` (or the `User` folder of a
portable Dolphin).

## Running on a real Wii

Copy `dist/apps/` to the SD card root (`sd:/apps/gemu/boot.dol`). ROMs are
looked up in `sd:/gemu/<machine>/`, `usb:/gemu/<machine>/`,
`sd:/roms/<machine>/`, `usb:/roms/<machine>/` and next to `boot.dol`.

A ROM path given as the first argument (HBC `<arguments>`) boots it directly.

## IBM PC 5150

The PC needs IBM's ROMs, found by their contents (any file name) in
`gemu/ibm5150/roms/` on the SD card or USB drive:

| ROM | Needed for |
|-----|------------|
| a 5150 BIOS, e.g. `BIOS_IBM5150_27OCT82_1501476_U33.bin` | always (the newest found is used) |
| `ibm-basic-1.00.rom` | Cassette BASIC, when no disk boots |
| `5000059_reduced_for_2732_or_27C32.bin` | a fixed disk (with the 10/27/82 BIOS or later) |

Disk images (`.img`, `.ima`, `.dsk`, ...) go in `gemu/ibm5150/` and are listed
when you pick the IBM PC: a diskette (up to 360K) boots from drive A:, a
bigger image is the fixed disk C: (IBM's 10 MB is 10,653,696 bytes, see
upstream's `MACHINES_X86.md`). The first entry boots with no disk, into
Cassette BASIC. **HOME > Drives** changes or ejects the diskettes in A: and B:.
Writes go back to the image files.

Controls: a USB keyboard and mouse work as they are. Without them, the D-pad
is the arrow keys, 2 Enter, 1 Esc, A Space, B Backspace, and - / + opens an
on-screen keyboard (Shift, Ctrl and Alt stay down until the next key, so
Ctrl, Alt, Del works too). Point the Wii Remote at the screen to move the
mouse, with A as its left button and B its right (HOME > Input turns this
off). The mouse can only say how far it moved, and drivers speed fast moves
up, so the cursor can end up away from where you point: point past an edge
of the screen to line them up again. GameCube controller (on the GameCube or
the Wii): A Enter, B Esc, X Space, Y Backspace, Z the on-screen keyboard,
the C stick the mouse - slow when tilted a little, fast all the way - with
R its left button and L its right.

The machine has a CGA card, 256K and a Microsoft serial mouse on COM1.
`tools/run-dolphin.sh` turns on Dolphin's emulated USB keyboard (your PC's
keyboard) in its own profile; keys your Wii Remote mapping also uses then
do both.

# Disclaimer
Like GEMU, this emulator is made with AI, mainly as an experiment to see how many different machines AI can emulate with only its datasheets, manuals, expected behaviors, etc described. I have enough programming experience to monitor the code and ensure its maintainable and not horrendous, so its not *fully* vibecoded, but still - if you are against AI software, this is not for you!