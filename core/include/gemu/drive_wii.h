#pragma once
/* Wii addition to upstream's gemu/drive.h (core/src/drive.c, marked "GEMU
 * for Wii"): the drive table lives for the whole program, but each machine
 * run starts with an empty one, as each desktop GEMU process does. */
void gemu_drive_reset_all(void);
