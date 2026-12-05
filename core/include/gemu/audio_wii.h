#pragma once
#include <stdbool.h>

/* CHIP-8 beeper: a looping square wave on one ASND voice. */
void wii_audio_init(void);
void wii_audio_beep(bool on);
void wii_audio_shutdown(void);

/* Wii additions to upstream's gemu/audio_out.h (core/src/audio_out_wii.c). */
typedef struct GemuAudioOut GemuAudioOut;
/* Samples handed to the hardware per refill: keep at least this much queued. */
#define GEMU_AUDIO_WII_CHUNK 1024u
/* Play the queue at speed x the rate it was opened with (e.g. to make one
 * emulated frame per vblank exactly what the hardware consumes). */
void gemu_audio_wii_set_speed(GemuAudioOut *a, float speed);
