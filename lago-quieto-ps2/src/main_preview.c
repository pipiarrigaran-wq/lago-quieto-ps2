/* Vista previa por software: renderiza cuadros del juego a PNG/PPM en Linux para revisar la interfaz. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "platform.h"
#include "game.h"
#include "mixer.h"
#include "script.h"
#include "../assets/assets_index.h"

#define W 640
#define H 448
static uint8_t *blob, *audio_blob;
static float fb[W * H][3];
typedef struct { int w, h; uint32_t *px; } Tex;
static Tex texs[64]; static int ntex = 1; static int tex_asset[64];
static int add_mode = 0, cx0 = 0, cy0 = 0, cx1 = W, cy1 = H;

int plat_init(void) { return 1; }
int plat_begin_frame(float *dt) { *dt = 1.0f / 60; return 1; }
void plat_end_frame(void) {}
int plat_screen_h(void) { return H; }
void plat_pad(PadState *p) { memset(p, 0, sizeof *p); }
void plat_audio_pump(void) {}
TexH plat_tex_load(int a) {
  const TexAsset *t = &ASSET_TABLE[a];
  Tex *T = &texs[ntex]; T->w = t->w; T->h = t->h; T->px = malloc(4 * t->w * t->h);
  const uint8_t *cl = blob + t->off, *d = blob + t->off + 1024;
  uint32_t pal[256];
  for (int i = 0; i < 256; i++) {
    int j = ((i & 0x18) == 8 || (i & 0x18) == 0x10) ? (i ^ 0x18) : i;
    int al = cl[j * 4 + 3]; al = al * 255 / 128; if (al > 255) al = 255;
    pal[i] = cl[j * 4] | (cl[j * 4 + 1] << 8) | (cl[j * 4 + 2] << 16) | (al << 24);
  }
  for (int i = 0; i < t->w * t->h; i++) T->px[i] = pal[d[i]];
  return ntex++;
}
void plat_tex_free(TexH t) { if (t > 0 && texs[t].px) { free(texs[t].px); texs[t].px = NULL; } }
void plat_blend(int m) { add_mode = m; }
void plat_clip(float a, float b, float c, float d) { cx0 = (int)a; cy0 = (int)b; cx1 = (int)c; cy1 = (int)d; }
void plat_clip_off(void) { cx0 = cy0 = 0; cx1 = W; cy1 = H; }
static void put(int x, int y, float r, float g, float b, float a) {
  if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1 || x < 0 || y < 0 || x >= W || y >= H) return;
  float *p = fb[y * W + x];
  if (add_mode) { p[0] += r * a; p[1] += g * a; p[2] += b * a; if (p[0] > 1) p[0] = 1; if (p[1] > 1) p[1] = 1; if (p[2] > 1) p[2] = 1; }
  else { p[0] += (r - p[0]) * a; p[1] += (g - p[1]) * a; p[2] += (b - p[2]) * a; }
}
#define CR(c) ((c & 255) / 255.0f)
#define CG(c) (((c >> 8) & 255) / 255.0f)
#define CB(c) (((c >> 16) & 255) / 255.0f)
#define CA(c) (((c >> 24) & 255) / 255.0f)
void plat_sprite(TexH t, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh, uint32_t col, int fx, int fy, int lin) {
  Tex *T = &texs[t]; if (!T->px) { fprintf(stderr, "textura liberada usada\n"); exit(2); }
  int x0 = (int)floorf(dx + 0.5f), x1 = (int)floorf(dx + dw + 0.5f), y0 = (int)floorf(dy + 0.5f), y1 = (int)floorf(dy + dh + 0.5f);
  for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
    float u = (x + 0.5f - dx) / dw, v = (y + 0.5f - dy) / dh;
    if (fx) u = 1 - u; if (fy) v = 1 - v;
    float tu = sx + u * sw, tv = sy + v * sh;
    int iu = (int)tu, iv = (int)tv; if (iu < 0 || iv < 0 || iu >= T->w || iv >= T->h) continue;
    uint32_t c = T->px[iv * T->w + iu];
    float a = CA(c) * CA(col);
    put(x, y, CR(c) * CR(col), CG(c) * CG(col), CB(c) * CB(col), a);
  }
}
void plat_rect(float x, float y, float w, float h, uint32_t c) {
  for (int j = (int)y; j < (int)(y + h + 0.5f); j++) for (int i = (int)x; i < (int)(x + w + 0.5f); i++) put(i, j, CR(c), CG(c), CB(c), CA(c));
}
static uint32_t mix(uint32_t a, uint32_t b, float t) {
  uint32_t o = 0; for (int s = 0; s < 32; s += 8) { float v = ((a >> s) & 255) * (1 - t) + ((b >> s) & 255) * t; o |= (uint32_t)v << s; } return o; }
void plat_rect_grad(float x, float y, float w, float h, uint32_t t, uint32_t b) {
  for (int j = 0; j < (int)h; j++) plat_rect(x, y + j, w, 1, mix(t, b, h > 1 ? (float)j / (h - 1) : 0));
}
void plat_rect_gradx(float x, float y, float w, float h, uint32_t l, uint32_t r) {
  for (int i = 0; i < (int)w; i++) plat_rect(x + i, y, 1, h, mix(l, r, w > 1 ? (float)i / (w - 1) : 0));
}
void plat_tri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c1, uint32_t c2, uint32_t c3) {
  int minx = (int)fminf(x1, fminf(x2, x3)), maxx = (int)fmaxf(x1, fmaxf(x2, x3)) + 1, miny = (int)fminf(y1, fminf(y2, y3)), maxy = (int)fmaxf(y1, fmaxf(y2, y3)) + 1;
  float den = (y2 - y3) * (x1 - x3) + (x3 - x2) * (y1 - y3); if (fabsf(den) < 1e-6f) return;
  for (int y = miny; y < maxy; y++) for (int x = minx; x < maxx; x++) {
    float px = x + .5f, py = y + .5f;
    float a = ((y2 - y3) * (px - x3) + (x3 - x2) * (py - y3)) / den, b = ((y3 - y1) * (px - x3) + (x1 - x3) * (py - y3)) / den, c = 1 - a - b;
    if (a < 0 || b < 0 || c < 0) continue;
    uint32_t col = mix(mix(c1, c2, b / fmaxf(a + b, 1e-6f)), c3, c);
    float aa = a + b > 1e-6f ? 1 : 1; (void)aa;
    put(x, y, CR(col), CG(col), CB(col), CA(col));
  }
}
static void save(const char *name) {
  FILE *f = fopen(name, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H; i++) for (int k = 0; k < 3; k++) fputc((int)(fminf(1, fmaxf(0, fb[i][k])) * 255 + 0.5f), f);
  fclose(f);
}
static PadState pad;
static void tap(unsigned b) { pad.pressed = b; pad.held = b; }
static void frame(void) { game_update(1.0f / 60, &pad); pad.pressed = pad.held = 0; pad.lx = pad.ly = 0; }
extern int bot_target(void);
static char seen[512];
static void shot(const char *tag) { char n[128]; memset(fb, 0, sizeof fb); game_draw(); snprintf(n, sizeof n, "/tmp/pv_%s.ppm", tag); save(n); printf("saved %s\n", n); }
int main(int argc, char **argv) {
  FILE *f = fopen("assets/assets.bin", "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); blob = malloc(n); if (fread(blob, 1, n, f) != (size_t)n) return 1; fclose(f);
  f = fopen("assets/audio.bin", "rb"); fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET); audio_blob = malloc(n); if (fread(audio_blob, 1, n, f) != (size_t)n) return 1; fclose(f);
  mix_init(audio_blob); game_init();
  srand(argc > 1 ? atoi(argv[1]) : 4);
  for (int i = 0; i < 90; i++) frame(); shot("title");
  tap(BTN_DOWN); frame(); tap(BTN_CROSS); frame(); for (int i = 0; i < 20; i++) frame(); shot("controls");
  tap(BTN_CIRCLE); frame(); frame(); tap(BTN_UP); frame(); tap(BTN_CROSS); frame();
  long fr = 0; int talk_shots = 0, choice_shots = 0, exp_shots[4] = {0};
  while (fr++ < 60 * 60 * 30) {
    int m = game_mode(), sc = game_scene();
    if (m == M_TRANS) { if (fr % 200 == 0 && !seen[300 + sc]) { } }
    if (m == M_EXPLORE) {
      if (!exp_shots[sc] && fr > 100) { for (int i = 0; i < 5; i++) frame(); char t[16]; snprintf(t, 16, "explore_s%d", sc + 1); shot(t); exp_shots[sc] = 1; }
      int tg = bot_target(); if (tg == 0) { tap(BTN_CROSS); } else pad.lx = tg > 0 ? 1.0f : -1.0f;
    } else if (m == M_TALK) {
      if (talk_shots < 4 && fr % 97 == 0) { for (int i = 0; i < 120; i++) frame(); char t[16]; snprintf(t, 16, "talk%d", talk_shots++); shot(t); }
      if (rand() % 3 == 0) tap(BTN_CROSS);
    } else if (m == M_CHOICE) {
      if (choice_shots < 2) { for (int i = 0; i < 20; i++) frame(); char t[16]; snprintf(t, 16, "choice%d", choice_shots++); shot(t); }
      int c = game_choice_count(); int k = rand() % c; if (rand() % 4 == 0) tap(k == 0 ? BTN_TRIANGLE : k == 1 ? BTN_CIRCLE : BTN_SQUARE);
    } else if (m == M_ENDING) {
      for (int i = 0; i < 60 * 12; i++) frame(); shot("ending"); break;
    }
    frame();
    static int jshot = 0;
    if (m == M_EXPLORE && !jshot && fr > 3000) { tap(BTN_TRIANGLE); frame(); for (int i = 0; i < 5; i++) frame(); shot("journal"); tap(BTN_TRIANGLE); frame(); jshot = 1; tap(BTN_START); frame(); for (int i = 0; i < 5; i++) frame(); shot("pause"); tap(BTN_START); frame(); }
  }
  return 0;
}
