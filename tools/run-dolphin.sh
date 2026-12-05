#!/usr/bin/env bash
# Build GEMU for Wii and start it in Dolphin.
#
#   tools/run-dolphin.sh [options] [ROM...]
#
#   ROM...            copy these ROMs onto the emulated SD card first
#                     (sd/gemu/<machine>/, machine chosen by extension; a
#                     file or folder under roms/ keeps its place, e.g.
#                     roms/ibm5150/roms/ -> gemu/ibm5150/roms/); everything
#                     in roms/ (roms/<machine>/... as it is) is copied too
#   --no-build        don't run make
#   --gc              the GameCube build (gemu-gc.dol).  Dolphin has no GC SD
#                     adapter, so the staged SD tree's gemu/ is baked into the
#                     DOL instead (make EMBED=...); Dolphin runs it at the
#                     GameCube's clock, so speeds are the real GC's.
#   --hbc             boot the Homebrew Channel instead of gemu.dol, with GEMU
#                     on the SD card (sd/apps/gemu/).  The first time, your
#                     Dolphin NAND (which must have the HBC installed) is
#                     copied into .dolphin/Wii; your own NAND is not touched.
#   --autotest[=N]    unattended run: scripted input (tests/autotest_wii.c),
#                     no controllers, fixture ROMs from tests/roms/<machine>/; saves the
#                     last frame (and audio) to build-autotest/dolphin/. With N
#                     the script stops and the machine freezes at poll N.
#   --seconds=S       autotest run time (default 40)
#   --netplay=HOST:PORT  autotest with the netplay script (Wii): load the
#                     staged smb.nes, connect to that Kaillera server (put in
#                     netplay.ini as the recent server, name "wii"), create a
#                     game and start it a few seconds later - have a second
#                     player join meanwhile (tools/kaillera_test_server.py
#                     is a local server)
#   --script=NAME     autotest with another script of tests/autotest_wii.c,
#                     e.g. ibm5150 (boot DOS from roms/ibm5150/DOS330-1.IMG:
#                     --script=ibm5150 roms/ibm5150)
#
# Normal runs use a repo-local Dolphin profile (.dolphin/) whose controller
# mappings are copied from your own Dolphin config on every run, with the
# Wii Remote set to sideways; your own Dolphin settings are never changed.
# The emulated SD card is synced from sd/ (sd/apps/gemu/ is the packaged app).
#
# Windows: run it from an MSYS2 or Git Bash shell, or tools\run-dolphin.cmd
# from PowerShell / cmd.  Dolphin.exe is looked for on PATH, in Program Files
# and in Downloads\dolphin*\Dolphin-x64\; set DOLPHIN=C:\...\Dolphin.exe if it
# is elsewhere.  Building needs devkitPro in MSYS2 (tools/install-devkitpro.sh);
# from Git Bash the script restarts itself in that MSYS2 shell.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
HBC_TITLE=000100014C554C5A          # "LULZ", the Homebrew Channel
HBC_DIR=title/00010001/4c554c5a

build=1 autotest= seconds=40 hbc= gc= netplay= script= roms=()
for arg in "$@"; do
    case $arg in
        --no-build)    build= ;;
        --hbc)         hbc=1 ;;
        --gc)          gc=1 ;;
        --autotest)    autotest=1 ;;
        --autotest=*)  autotest=${arg#*=} ;;
        --seconds=*)   seconds=${arg#*=} ;;
        --netplay=*)   netplay=${arg#*=}; autotest=${autotest:-1} ;;
        --script=*)    script=${arg#*=}; autotest=${autotest:-1} ;;
        -h|--help)     sed -n '2,/^set -e/s/^# \{0,1\}//p' "$0"; exit 0 ;;
        -*)            echo "unknown option: $arg" >&2; exit 2 ;;
        *)             roms+=("$arg") ;;
    esac
done

windows=
case $(uname -s) in MINGW*|MSYS*|CYGWIN*) windows=1 ;; esac

# Building on Windows needs devkitPro's MSYS2 (its make and toolchain).  From
# Git Bash, or any shell without them, carry on in that MSYS2 instead.
if [ -n "$windows" ] && [ -n "$build" ] && [ -z "${DEVKITPRO:-}" ] && [ -z "${GEMU_MSYS2:-}" ]; then
    for b in /c/devkitPro/msys2/usr/bin/bash.exe /c/msys64/usr/bin/bash.exe; do
        r=${b%/usr/bin/bash.exe}
        if [ -x "$b" ] && { [ -d "$r/opt/devkitpro/devkitPPC" ] || [ -d /c/devkitPro/devkitPPC ]; }; then
            export GEMU_MSYS2=1 MSYSTEM=MSYS CHERE_INVOKING=1 MSYS2_PATH_TYPE=inherit
            # A login shell may start in $HOME: go back here (Windows path,
            # which either shell understands) before running the script.
            exec "$b" -lc 'cd "$1" && shift && exec bash "$@"' bash "$(cygpath -m "$PWD")" "$0" "$@"
        fi
    done
    echo "devkitPro not found: run tools/install-devkitpro.sh in an MSYS2 shell" >&2
    echo "(https://www.msys2.org), or use --no-build with a gemu.dol built elsewhere." >&2
    exit 1
fi

# Paths handed to Dolphin (arguments, its .ini files): native ones on Windows.
winpath() { if [ -n "$windows" ]; then cygpath -m "$1"; else printf '%s\n' "$1"; fi; }

if [ -n "$windows" ]; then
    # Windows' own folders, asked of Windows (the shell may not carry
    # %USERPROFILE% and friends, e.g. a login shell started from another).
    winhome=$(cygpath -u "$(cygpath -F 40)")       # CSIDL_PROFILE
    appdata=$(cygpath -u "$(cygpath -F 26)")       # CSIDL_APPDATA
    pf=$(cygpath -u "$(cygpath -F 38)")            # CSIDL_PROGRAM_FILES
    if [ -n "${DOLPHIN:-}" ]; then
        DOLPHIN=$(cygpath -u "$DOLPHIN")
    else
        shopt -s nullglob
        cands=("$(command -v Dolphin.exe || true)" "$pf"/Dolphin*/Dolphin.exe
               "$winhome"/Downloads/[dD]olphin*/Dolphin-x64/Dolphin.exe)
        shopt -u nullglob
        DOLPHIN=
        for c in "${cands[@]}"; do   # the newest one
            [ -f "$c" ] && { [ -z "$DOLPHIN" ] || [ "$c" -nt "$DOLPHIN" ]; } && DOLPHIN=$c
        done
        [ -n "$DOLPHIN" ] || { echo "Dolphin.exe not found (set DOLPHIN=C:\\...\\Dolphin.exe)" >&2; exit 1; }
    fi
    [ -f "$DOLPHIN" ] || { echo "$DOLPHIN not found (set DOLPHIN=...)" >&2; exit 1; }
    # Dolphin's own user folder: User\ next to a portable Dolphin.exe, else
    # %APPDATA%\Dolphin Emulator (older versions: Documents\Dolphin Emulator).
    dolphin_dir=$(dirname "$DOLPHIN")
    if [ -f "$dolphin_dir/portable.txt" ]; then
        user_dir=$dolphin_dir/User
    else
        user_dir="$appdata/Dolphin Emulator"
        docs="$winhome/Documents/Dolphin Emulator"
        [ ! -d "$user_dir" ] && [ -d "$docs" ] && user_dir=$docs
    fi
    USER_CFG=$user_dir/Config
    USER_NAND=$user_dir/Wii
else
    DOLPHIN=${DOLPHIN:-dolphin-emu}
    command -v "$DOLPHIN" >/dev/null || { echo "$DOLPHIN not found (set DOLPHIN=...)" >&2; exit 1; }
    USER_CFG=${XDG_CONFIG_HOME:-$HOME/.config}/dolphin-emu
    USER_NAND=${XDG_DATA_HOME:-$HOME/.local/share}/dolphin-emu/Wii
fi

# Python for the .ini edits and the GC embed pack (Windows: often just
# "python", or only the py launcher).  A command line, so used unquoted.
PYTHON=
for p in python3 python "py -3"; do
    $p -c '' >/dev/null 2>&1 && { PYTHON=$p; break; }
done
[ -n "$PYTHON" ] || { echo "Python 3 not found" >&2; exit 1; }

machine_for() {   # ROM file -> machine folder name
    case ${1,,} in
        *.ch8|*.c8|*.chip8|*.8o) echo chip8 ;;
        *.a26) echo atari2600 ;;
        *.nes|*.nesstate) echo nes ;;
        *.img|*.ima|*.dsk|*.vfd|*.flp|*.hdd|*.hdf) echo ibm5150 ;;
        *) return 1 ;;
    esac
}

# stage FILE|DIR: onto the SD card.  Under roms/ it keeps its place there
# (roms/ibm5150/roms/x.bin -> gemu/ibm5150/roms/x.bin); elsewhere a file
# goes by extension.  Prints how many files.
stage() {
    local src=$1 abs rel n=0 f
    abs=$(cd "$(dirname "$src")" && pwd)/$(basename "$src")
    rel=${abs#"$ROOT/roms/"}
    if [ "$rel" != "$abs" ] && [[ $rel == */* || -d $abs ]]; then
        if [ -d "$abs" ]; then
            while IFS= read -r -d '' f; do
                mkdir -p "$sd/gemu/$(dirname "${f#"$ROOT/roms/"}")"
                cp "$f" "$sd/gemu/${f#"$ROOT/roms/"}"; n=$((n + 1))
            done < <(find "$abs" -type f ! -name '.*' -print0)
        else
            mkdir -p "$sd/gemu/$(dirname "$rel")" && cp "$abs" "$sd/gemu/$rel"; n=1
        fi
    else
        local m
        m=$(machine_for "$abs") || { echo "no machine for $src" >&2; exit 1; }
        mkdir -p "$sd/gemu/$m" && cp "$abs" "$sd/gemu/$m/"; n=1
    fi
    echo "$n"
}

# ── Build ────────────────────────────────────────────────────────────────────
if [ -z "${DEVKITPRO:-}" ] && [ -f /etc/profile.d/devkit-env.sh ]; then
    # shellcheck disable=SC1091
    source /etc/profile.d/devkit-env.sh
fi
sfx=${gc:+-gc}
[ -n "$gc" ] && [ -n "$hbc" ] && { echo "--hbc is Wii only" >&2; exit 2; }
if [ -n "$autotest" ]; then
    dol=$ROOT/gemu$sfx-autotest.dol profile=$ROOT/build$sfx-autotest/dolphin sd=$profile/sd
else
    dol=$ROOT/gemu$sfx.dol profile=$ROOT/.dolphin sd=$ROOT/sd
fi
build_dol() {   # GameCube: after staging, since the SD tree goes into the DOL
    [ -n "$build" ] || return 0
    local mk=(make -C "$ROOT" --no-print-directory PYTHON="$PYTHON")
    [ -n "$gc" ] && mk+=(PLATFORM=gc EMBED="$sd/gemu")
    [ -n "$netplay" ] && mk+=(AUTOTEST_NETPLAY=1)
    [ -n "$script" ] && mk+=(AUTOTEST_SCRIPT="$script")
    if [ -n "$autotest" ]; then
        rm -rf "$ROOT/build$sfx-autotest/core" "$ROOT/build$sfx-autotest/hardware" \
               "$ROOT/build$sfx-autotest/tests"   # AUTOTEST=N is baked in
        "${mk[@]}" AUTOTEST="$autotest"
    elif [ -n "$gc" ]; then
        "${mk[@]}"
    else
        "${mk[@]}" package
    fi
}
[ -z "$gc" ] && build_dol

# ── SD card ──────────────────────────────────────────────────────────────────
mkdir -p "$sd/apps/gemu" "$sd/gemu/chip8" "$sd/gemu/atari2600" "$sd/gemu/nes"
if [ -n "$autotest" ]; then              # fixtures: tests/roms/<machine>/
    rm -rf "$sd/gemu" && mkdir -p "$sd/gemu"
    for d in "$ROOT"/tests/roms/*/; do
        m=$(basename "$d"); mkdir -p "$sd/gemu/$m"; cp "$d"* "$sd/gemu/$m/" 2>/dev/null || true
    done
fi
[ -d "$ROOT/dist/apps/gemu" ] && cp "$ROOT"/dist/apps/gemu/* "$sd/apps/gemu/"
[ -n "$netplay" ] && printf 'user=wii\nconn=3\nserver=%s\n' "$netplay" > "$sd/gemu/netplay.ini"
for rom in "${roms[@]}"; do
    [ -e "$rom" ] || { echo "$rom: no such file" >&2; exit 1; }
    stage "$rom" >/dev/null
done
# Normal runs also stage the repo's roms/ folder (gitignored): files directly
# in roms/ go by extension, roms/<machine>/... as they are.
if [ -z "$autotest" ] && [ -d "$ROOT/roms" ]; then
    staged=0
    for f in "$ROOT"/roms/*; do
        [ -e "$f" ] || continue
        if [ -f "$f" ] && ! machine_for "$f" >/dev/null; then continue; fi
        staged=$((staged + $(stage "$f")))
    done
    [ "$staged" -gt 0 ] && echo "Staged $staged ROM(s) from roms/"
fi
[ -n "$gc" ] && build_dol
[ -f "$dol" ] || { echo "$dol missing (build first)" >&2; exit 1; }

# ── Dolphin profile ──────────────────────────────────────────────────────────
mkdir -p "$profile/Config"
if [ -z "$autotest" ]; then
    for f in WiimoteNew.ini GCPadNew.ini; do
        [ -f "$USER_CFG/$f" ] && cp "$USER_CFG/$f" "$profile/Config/$f"
    done
fi

# set_ini FILE SECTION KEY VALUE... : update keys, keep everything else.
set_ini() {
    $PYTHON -I - "$@" <<'EOF'
import configparser, sys
path, args = sys.argv[1], sys.argv[2:]
ini = configparser.ConfigParser(interpolation=None, strict=False)
ini.optionxform = str
ini.read(path)
for sec, key, val in zip(args[0::3], args[1::3], args[2::3]):
    if not ini.has_section(sec): ini.add_section(sec)
    ini.set(sec, key, val)
with open(path, "w") as f: ini.write(f)
EOF
}

cfg=$profile/Config
set_ini "$cfg/Dolphin.ini" \
    Core WiiSDCard True  Core WiiSDCardEnableFolderSync True \
    General WiiSDCardPath "$(winpath "$profile/WiiSD.raw")" \
    General WiiSDCardSyncFolder "$(winpath "$sd")/" \
    Interface ConfirmStop False  Interface ShowSplash False \
    AutoUpdate UpdateTrack ""

if [ -n "$autotest" ]; then
    # Scripted input only: no emulated controllers to pick up stray keys.
    set_ini "$cfg/Dolphin.ini" Core SIDevice0 0  Core SIDevice1 0 \
        Core SIDevice2 0  Core SIDevice3 0  Movie DumpFrames True  DSP DumpAudio True
    set_ini "$cfg/GFX.ini" Settings DumpFramesAsImages True
    set_ini "$cfg/WiimoteNew.ini" Wiimote1 Source 0  Wiimote2 Source 0 \
        Wiimote3 Source 0  Wiimote4 Source 0  BalanceBoard Source 0
else
    set_ini "$cfg/WiimoteNew.ini" Wiimote1 "Options/Sideways Wiimote" True
    # GameCube controller 1 plugged in (6 = standard controller)
    [ -n "$gc" ] && set_ini "$cfg/Dolphin.ini" Core SIDevice0 6
    # Wii: an emulated USB keyboard (your PC's keyboard), for the IBM 5150
    [ -z "$gc" ] && set_ini "$cfg/Dolphin.ini" Core WiiKeyboard True
fi

# ── Run ──────────────────────────────────────────────────────────────────────
if [ -n "$hbc" ] && [ -z "$autotest" ]; then
    if [ ! -d "$profile/Wii/$HBC_DIR" ]; then
        [ -d "$USER_NAND/$HBC_DIR" ] || {
            echo "The Homebrew Channel isn't installed in $USER_NAND." >&2
            echo "Install it in Dolphin first (e.g. with the HackMii installer)." >&2
            exit 1; }
        echo "Copying your Dolphin NAND into $profile/Wii (once)..."
        mkdir -p "$profile/Wii" && cp -a "$USER_NAND/." "$profile/Wii/"
    fi
    echo "Starting the Homebrew Channel; GEMU is in sd/apps/gemu/"
    exec "$DOLPHIN" -u "$(winpath "$profile")" -n "$HBC_TITLE"
fi
if [ -z "$autotest" ]; then
    echo "Starting $dol"
    echo "ROMs: $sd/gemu/<machine>/   Dolphin profile: $profile"
    exec "$DOLPHIN" -u "$(winpath "$profile")" -e "$(winpath "$dol")"
fi

rm -rf "$profile/Dump"
echo "Autotest${autotest:+ (AUTOTEST=$autotest)}: running Dolphin for ${seconds}s..."
dolphin_args=(--batch -u "$(winpath "$profile")" -e "$(winpath "$dol")")
if [ -n "$windows" ]; then
    # timeout would kill Dolphin.exe outright, leaving the audio dump
    # unfinished; closing its window (taskkill without /F) stops it cleanly.
    "$DOLPHIN" "${dolphin_args[@]}" >"$profile/dolphin.log" 2>&1 &
    pid=$!
    sleep "$seconds"
    winpid=$(cat "/proc/$pid/winpid" 2>/dev/null || true)
    if [ -n "$winpid" ]; then taskkill //PID "$winpid" >/dev/null 2>&1 || true; fi
    for _ in $(seq 20); do kill -0 "$pid" 2>/dev/null || break; sleep 0.5; done
    if kill -0 "$pid" 2>/dev/null; then
        if [ -n "$winpid" ]; then taskkill //F //PID "$winpid" >/dev/null 2>&1 || true; fi
        kill "$pid" 2>/dev/null || true
    fi
    wait "$pid" 2>/dev/null || true
else
    timeout "$seconds" "$DOLPHIN" "${dolphin_args[@]}" >"$profile/dolphin.log" 2>&1 || true
fi
# Dolphin finishes writing the dump while shutting down; give it a moment.
frame=
for _ in $(seq 20); do
    frame=$(ls -t "$profile"/Dump/Frames/*.png 2>/dev/null | head -1 || true)
    [ -n "$frame" ] && break
    sleep 0.5
done
[ -n "$frame" ] || { echo "no frame dumped; see $profile/dolphin.log" >&2; exit 1; }
cp "$frame" "$profile/last-frame.png"
audio=$(ls "$profile"/Dump/Audio/*_dspdump1.wav 2>/dev/null | head -1 || true)
[ -n "$audio" ] && cp "$audio" "$profile/audio.wav"
echo "frame: $profile/last-frame.png"
[ -n "$audio" ] && echo "audio: $profile/audio.wav"
exit 0
