#!/bin/sh
# Install devkitPro's Wii toolchain (devkitPPC + libogc) on Arch Linux, or on
# Windows in an MSYS2 shell (https://www.msys2.org; devkitPro then lives in
# C:\msys64\opt\devkitpro).
# Official steps from https://devkitpro.org/wiki/devkitPro_pacman
set -e

case $(uname -s) in
    MINGW*|MSYS*|CYGWIN*)
        command -v pacman >/dev/null || {
            echo "Run this in an MSYS2 shell (https://www.msys2.org), not Git Bash -" >&2
            echo "or use devkitPro's own installer: https://github.com/devkitPro/installer/releases" >&2
            exit 1; }
        sudo=  os=windows ;;
    *)  sudo=sudo os=linux ;;
esac

$sudo pacman-key --recv BC26F752D25B92CE272E0F44F7FD5492264BB9D0 --keyserver keyserver.ubuntu.com
$sudo pacman-key --lsign BC26F752D25B92CE272E0F44F7FD5492264BB9D0
$sudo pacman -U --noconfirm https://pkg.devkitpro.org/devkitpro-keyring.pkg.tar.zst

if ! grep -q '^\[dkp-libs\]' /etc/pacman.conf; then
    printf '\n[dkp-libs]\nServer = https://pkg.devkitpro.org/packages\n\n[dkp-%s]\nServer = https://pkg.devkitpro.org/packages/%s/$arch/\n' "$os" "$os" \
        | $sudo tee -a /etc/pacman.conf
fi

$sudo pacman -Syu --needed wii-dev
[ "$os" = windows ] && $sudo pacman -S --needed --noconfirm make diffutils
echo
echo "Done. devkitPro is in /opt/devkitpro (open a new shell to pick up its settings)."
