#ifndef MIXER_H
#define MIXER_H
#include <stdint.h>
/* Mezclador por software: musica en bucle + efectos + ambiente. Salida: PCM 16 bit mono a AUDIO_RATE. */
void mix_init(const uint8_t *audio_blob);
int  mix_play(int clip, float vol, int loop);   /* devuelve id de voz */
void mix_stop(int voice);
void mix_fade_to(int voice, float vol, float seconds, int stop_when_silent);
void mix_set_master(float v);
void mix_render(int16_t *out, int n);           /* n muestras mono */
void mix_update(float dt);                      /* avanza fundidos */
#endif
