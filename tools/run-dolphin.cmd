@echo off
rem tools\run-dolphin.sh for PowerShell / cmd: runs it in the MSYS2 shell
rem that holds devkitPro (see tools/install-devkitpro.sh).  Same options:
rem   tools\run-dolphin.cmd [--gc] [--hbc] [--no-build] [ROM...]
setlocal
set "MSYS_BASH="
for %%b in ("C:\devkitPro\msys2\usr\bin\bash.exe" "C:\msys64\usr\bin\bash.exe") do (
    if not defined MSYS_BASH if exist %%b set "MSYS_BASH=%%~b"
)
if not defined MSYS_BASH (
    echo MSYS2 not found: install it from https://www.msys2.org, then run 1>&2
    echo tools/install-devkitpro.sh in an MSYS2 shell. 1>&2
    exit /b 1
)
set MSYSTEM=MSYS
set CHERE_INVOKING=1
set MSYS2_PATH_TYPE=inherit
set GEMU_MSYS2=1
cd /d "%~dp0.."
"%MSYS_BASH%" -l tools/run-dolphin.sh %*
exit /b %ERRORLEVEL%
