#pragma once
/*
 * Upstream's audio/tia_sound.h and apu2a03.h still include <SDL2/SDL.h>,
 * though their sound
 * goes through gemu/audio_out.h (core/src/audio_out_wii.c on the Wii)
 * and nothing from SDL is used.  The Wii has no SDL: this empty header lets
 * it compile unchanged.
 */
