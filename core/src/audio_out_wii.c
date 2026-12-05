/*
 * Upstream's audio output (gemu/audio_out.h) on ASND, so upstream sound code
 * (audio/tia_sound.c, audio/apu2a03.c) runs unchanged.
 *
 * Queued float samples go into a ring of int16; an ASND voice streams it
 * through a chain of DMA buffers, refilled from its callback (which runs in
 * the audio interrupt, once per mixing pass) whenever the voice's next-buffer
 * slot is free.  GEMU_AUDIO_WII_CHUNK samples go out at a time, so callers
 * should keep at least that much queued.  The ring has one producer (the
 * emulator) and one consumer (the callback), so plain volatile indices are
 * enough.  When the ring runs dry the last sample fades to silence, so a
 * paused machine just goes quiet.
 *
 * One output at a time, mono only (the Wii's machines open one sound chip).
 */
#include "gemu/audio_out.h"
#include "gemu/audio_wii.h"

#include <gccore.h>
#include <asndlib.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define VOICE      1                 /* voice 0 is the CHIP-8 beeper */
#define RING       16384             /* samples (power of two) */
/* Samples per DMA buffer: longer than one ASND mixing pass (~21 ms), which
 * is how often the callback runs - with shorter buffers the voice would
 * starve between passes and play slow, with gaps. */
#define CHUNK      GEMU_AUDIO_WII_CHUNK
#define N_CHUNKS   4

struct GemuAudioOut {
    int               rate;
    float             speed;
    bool              playing;
    int16_t           last;              /* held on underrun to avoid clicks */
    volatile uint32_t underruns;         /* buffers the ring couldn't fill */
};

static GemuAudioOut      out;
static bool              out_open;
static int16_t           ring[RING];
static volatile uint32_t ring_r, ring_w;      /* free-running indices */
static int16_t           dma[N_CHUNKS][CHUNK] __attribute__((aligned(32)));
static int               dma_next;

static void fill(int16_t *buf)
{
    if (ring_w - ring_r < CHUNK && out.playing) out.underruns++;
    int16_t last = out.last;
    for (unsigned i = 0; i < CHUNK; i++) {
        if (ring_r != ring_w) last = ring[ring_r++ & (RING - 1)];
        else if (last) last -= last / 16 + (last > 0 ? 1 : -1);   /* fade to 0 */
        buf[i] = last;
    }
    out.last = last;
    DCFlushRange(buf, sizeof(dma[0]));
}

static void voice_cb(s32 voice)
{
    if (!ASND_TestVoiceBufferReady(voice)) return;   /* next slot still queued */
    int16_t *buf = dma[dma_next];
    dma_next = (dma_next + 1) % N_CHUNKS;
    fill(buf);
    ASND_AddVoice(voice, buf, sizeof(dma[0]));
}

static s32 pitch(void) { return (s32)(out.rate * out.speed + 0.5f); }

GemuAudioOut *gemu_audio_open_channels(const char *who, int rate, unsigned channels)
{
    if (out_open || channels != 1 || rate <= 0) {
        printf("%s: no audio (%s)\n", who, out_open ? "output already open" : "mono only");
        return NULL;
    }
    memset(&out, 0, sizeof(out));
    out.rate  = rate;
    out.speed = 1.0f;
    ring_r = ring_w = 0;
    out_open = true;

    ASND_Pause(0);
    dma_next = 1;
    fill(dma[0]);
    ASND_SetVoice(VOICE, VOICE_MONO_16BIT, pitch(), 0, dma[0], sizeof(dma[0]),
                  200, 200, voice_cb);         /* of 255: headroom vs. clipping */
    out.playing = true;
    return &out;
}

GemuAudioOut *gemu_audio_open(const char *who, int rate)
{
    return gemu_audio_open_channels(who, rate, 1);
}

void gemu_audio_close(GemuAudioOut *a)
{
    if (!a || !out_open) return;
    ASND_StopVoice(VOICE);
    a->playing = false;
    out_open = false;
}

void gemu_audio_flush(GemuAudioOut *a)
{
    if (a) ring_r = ring_w;
}

void gemu_audio_queue(GemuAudioOut *a, const float *samples, size_t n)
{
    if (!a) return;
    for (size_t i = 0; i < n; i++) {
        if (ring_w - ring_r >= RING) break;          /* full: drop the rest */
        float v = samples[i] * 32767.0f;
        ring[ring_w & (RING - 1)] = (int16_t)(v > 32767.0f ? 32767 : v < -32768.0f ? -32768 : v);
        ring_w++;
    }
}

/* In the units the caller queued: float bytes. */
uint32_t gemu_audio_queued(const GemuAudioOut *a)
{
    return a ? (ring_w - ring_r) * (uint32_t)sizeof(float) : 0;
}

uint32_t gemu_audio_underruns(const GemuAudioOut *a)
{
    return a ? a->underruns : 0;
}

void gemu_audio_wii_set_speed(GemuAudioOut *a, float speed)
{
    if (!a) return;
    a->speed = speed;
    if (a->playing) ASND_ChangePitchVoice(VOICE, pitch());
}
