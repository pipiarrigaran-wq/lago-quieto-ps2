#include <string.h>
#include "mixer.h"
#include "../assets/audio_index.h"

#define MAXV 12
typedef struct {
  int active, clip, loop;
  const int16_t *data;
  unsigned len, pos;
  float vol, target, rate;      /* rate: cambio de volumen por segundo */
  int stop_at_zero;
} Voice;

static Voice V[MAXV];
static const uint8_t *blob;
static float master = 1.0f;

void mix_init(const uint8_t *audio_blob) { blob = audio_blob; memset(V, 0, sizeof V); }
void mix_set_master(float v) { master = v; }

int mix_play(int clip, float vol, int loop) {
  if (!blob || clip < 0 || clip >= AU__COUNT) return -1;
  for (int i = 0; i < MAXV; i++) {
    if (!V[i].active) {
      V[i].active = 1; V[i].clip = clip; V[i].loop = loop;
      V[i].data = (const int16_t *)(blob + AUDIO_TABLE[clip].off);
      V[i].len = AUDIO_TABLE[clip].samples; V[i].pos = 0;
      V[i].vol = V[i].target = vol; V[i].rate = 0; V[i].stop_at_zero = 0;
      return i;
    }
  }
  return -1;
}
void mix_stop(int v) { if (v >= 0 && v < MAXV) V[v].active = 0; }
void mix_fade_to(int v, float vol, float seconds, int stop_when_silent) {
  if (v < 0 || v >= MAXV || !V[v].active) return;
  V[v].target = vol;
  V[v].rate = seconds > 0.001f ? (vol - V[v].vol) / seconds : 1000.0f * (vol >= V[v].vol ? 1 : -1);
  V[v].stop_at_zero = stop_when_silent;
}
void mix_update(float dt) {
  for (int i = 0; i < MAXV; i++) {
    Voice *v = &V[i];
    if (!v->active || v->rate == 0) continue;
    v->vol += v->rate * dt;
    if ((v->rate > 0 && v->vol >= v->target) || (v->rate < 0 && v->vol <= v->target)) {
      v->vol = v->target; v->rate = 0;
      if (v->stop_at_zero && v->vol <= 0.0001f) v->active = 0;
    }
  }
}
void mix_render(int16_t *out, int n) {
  static int32_t acc[2048];
  if (n > 2048) n = 2048;
  memset(acc, 0, sizeof(int32_t) * n);
  for (int i = 0; i < MAXV; i++) {
    Voice *v = &V[i];
    if (!v->active) continue;
    int g = (int)(v->vol * master * 256.0f);
    for (int k = 0; k < n; k++) {
      if (v->pos >= v->len) {
        if (v->loop) v->pos = 0; else { v->active = 0; break; }
      }
      acc[k] += (v->data[v->pos++] * g) >> 8;
    }
  }
  for (int k = 0; k < n; k++) {
    int32_t s = acc[k];
    out[k] = (int16_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
  }
}
