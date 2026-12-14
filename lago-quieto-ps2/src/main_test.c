/* Plataforma de pruebas (Linux, sin video): un bot juega el juego completo con el mando virtual. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "platform.h"
#include "game.h"
#include "mixer.h"
#include "script.h"
#include "../assets/assets_index.h"

static uint8_t *audio_blob;
static unsigned long draws;
int plat_init(void) { return 1; }
int plat_begin_frame(float *dt) { *dt = 1.0f / 60; return 1; }
void plat_end_frame(void) {}
int plat_screen_h(void) { return 448; }
void plat_pad(PadState *p) { memset(p, 0, sizeof *p); }
static int next_tex = 1;
TexH plat_tex_load(int a) { (void)a; return next_tex++; }
void plat_tex_free(TexH t) { (void)t; }
void plat_blend(int m) { (void)m; }
void plat_sprite(TexH t, float a, float b, float c, float d, float e, float f, float g, float h, uint32_t col, int fx, int fy, int lin) {
  (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)col;(void)fx;(void)fy;(void)lin;
  if (!t) { fprintf(stderr, "sprite con textura invalida\n"); exit(2); } draws++; }
void plat_rect(float x, float y, float w, float h, uint32_t c) { (void)x;(void)y;(void)w;(void)h;(void)c; draws++; }
void plat_rect_grad(float x, float y, float w, float h, uint32_t a, uint32_t b) { (void)x;(void)y;(void)w;(void)h;(void)a;(void)b; draws++; }
void plat_rect_gradx(float x, float y, float w, float h, uint32_t a, uint32_t b) { (void)x;(void)y;(void)w;(void)h;(void)a;(void)b; draws++; }
void plat_tri(float a, float b, float c, float d, float e, float f, uint32_t g, uint32_t h, uint32_t i) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;(void)h;(void)i; draws++; }
void plat_clip(float a, float b, float c, float d) { (void)a;(void)b;(void)c;(void)d; }
void plat_clip_off(void) {}
void plat_audio_pump(void) {}

static PadState pad;
static void tap(unsigned b) { pad.pressed = b; pad.held = b; }
static void frame(void) {
  game_update(1.0f / 60, &pad);
  game_draw();
  { static int16_t buf[1470]; mix_render(buf, 735); }
  pad.pressed = 0; pad.held = 0; pad.lx = pad.ly = 0;
}
extern int game_exit_blocked(void);

int main(int argc, char **argv) {
  unsigned seed = argc > 1 ? (unsigned)atoi(argv[1]) : 1;
  int forced = argc > 2 ? atoi(argv[2]) : -1;   /* opcion fija (0..2) o -1 = al azar */
  FILE *f = fopen("assets/audio.bin", "rb"); if (!f) { perror("audio.bin"); return 1; }
  fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  audio_blob = malloc(n); if (fread(audio_blob, 1, n, f) != (size_t)n) return 1; fclose(f);
  mix_init(audio_blob);
  game_init();
  srand(seed);
  long frames = 0, maxf = 60 * 60 * 40;
  int last_mode = -1, last_scene = -1;
  /* titulo: Empezar */
  for (int i = 0; i < 30; i++) frame();
  tap(BTN_CROSS); frame();
  while (frames++ < maxf) {
    int m = game_mode();
    if (m != last_mode || game_scene() != last_scene) { last_mode = m; last_scene = game_scene(); }
    if (m == M_EXPLORE) {
      /* interactuar con el punto mas cercano: caminar hacia los puntos pendientes */
      extern int bot_target(void);
      int tgt = bot_target();
      if (tgt == 0) { pad.lx = 0; tap(BTN_CROSS); }
      else pad.lx = tgt > 0 ? 1.0f : -1.0f;
    } else if (m == M_TALK) { if (rand() % 3 == 0) tap(BTN_CROSS); }
    else if (m == M_CHOICE) {
      int c = game_choice_count();
      int k = forced >= 0 ? (forced < c ? forced : c - 1) : rand() % c;
      if (rand() % 4 == 0) tap(k == 0 ? BTN_TRIANGLE : k == 1 ? BTN_CIRCLE : BTN_SQUARE);
    }
    else if (m == M_ENDING) {
      if (game_ending_ready()) {
        printf("seed %u forced %d -> FINAL %d (confesso=%d confianza=%d) frames=%ld draws=%lu\n", seed, forced, game_ending_shown(),
               game_var(V_CONFESSED), game_var(V_TRUST), frames, draws);
        return 0;
      }
    }
    frame();
  }
  printf("TIMEOUT mode=%d scene=%d exit_blocked=%d\n", game_mode(), game_scene(), game_exit_blocked());
  return 3;
}
