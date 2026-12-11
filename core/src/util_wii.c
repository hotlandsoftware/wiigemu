/*
 * Upstream's gemu/util.h for the Wii and GameCube: its util.c sleeps with
 * nanosleep and keeps settings in $HOME/.gemu; here settings live in the
 * gemu folder on the SD card (or USB drive), next to the ROMs.
 */
#include "gemu/util.h"
#include "gemu/wii.h"

#include <stdio.h>
#include <sys/iosupport.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

uint32_t wii_slept_us;

void gemu_sleep_ms(unsigned ms)
{
    usleep(ms * 1000u);
    wii_slept_us += ms * 1000u;
}

/* <storage>/gemu/<file>: the SD card's if it has a gemu folder, else the
 * USB drive's, else the SD card's anyway. */
void gemu_config_path(char *out, size_t len, const char *file)
{
    static const char *const roots[] = { "sd:/gemu", "usb:/gemu" };
    const char *root = roots[0];
    struct stat st;
    for (size_t i = 0; i < sizeof(roots) / sizeof(roots[0]); i++)
        if (stat(roots[i], &st) == 0 && S_ISDIR(st.st_mode)) { root = roots[i]; break; }
    snprintf(out, len, "%s/%s", root, file);
}

void gemu_ensure_parent_dir(const char *path)
{
    char dir[512];
    snprintf(dir, sizeof(dir), "%s", path);
    /* libogc's mkdir() reads through a null pointer for a device that isn't
     * there (no SD card: the GameCube without an SD adapter) */
    if (!GetDeviceOpTab(dir)) return;
    char *sep = strrchr(dir, '/');
    if (sep && sep > dir && sep[-1] != ':') { *sep = '\0'; mkdir(dir, 0777); }
}
