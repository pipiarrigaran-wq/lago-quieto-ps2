/* Capa de plataforma de "Lago Quieto". La logica del juego (game.c) solo habla con esto.
 * Hay dos implementaciones: main_ps2.c (consola) y main_test.c (Linux, sin video, para pruebas). */
#ifndef PLATFORM_H
#define PLATFORM_H
#include <stdint.h>

#define RGBA(r, g, b, a) ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) | ((uint32_t)(a) << 24))

/* botones (misma disposicion que libpad, ya invertidos: 1 = apretado) */
enum {
  BTN_SELECT = 0x0001, BTN_L3 = 0x0002, BTN_R3 = 0x0004, BTN_START = 0x0008,
  BTN_UP = 0x0010, BTN_RIGHT = 0x0020, BTN_DOWN = 0x0040, BTN_LEFT = 0x0080,
  BTN_L2 = 0x0100, BTN_R2 = 0x0200, BTN_L1 = 0x0400, BTN_R1 = 0x0800,
  BTN_TRIANGLE = 0x1000, BTN_CIRCLE = 0x2000, BTN_CROSS = 0x4000, BTN_SQUARE = 0x8000
};

typedef struct {
  unsigned held;      /* botones apretados ahora */
  unsigned pressed;   /* botones que se apretaron en este cuadro */
  float lx, ly, rx, ry; /* sticks, -1..1 (arriba = -1) */
  int connected;
} PadState;

typedef int TexH;     /* 0 = invalido */
enum { BLEND_NORMAL = 0, BLEND_ADD = 1 };

/* ciclo */
int   plat_init(void);
int   plat_begin_frame(float *dt);   /* 0 = salir */
void  plat_end_frame(void);
int   plat_screen_h(void);           /* 448 NTSC, 512 PAL */
void  plat_pad(PadState *p);

/* video */
TexH  plat_tex_load(int asset_id);   /* textura T8 del paquete de assets */
void  plat_tex_free(TexH t);
void  plat_blend(int mode);
/* dibuja un trozo (sx,sy,sw,sh en texels) de la textura en (dx,dy,dw,dh) de pantalla. flipx/flipy invierten. */
void  plat_sprite(TexH t, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh,
                  uint32_t rgba, int flipx, int flipy, int linear);
void  plat_rect(float x, float y, float w, float h, uint32_t rgba);
void  plat_rect_grad(float x, float y, float w, float h, uint32_t top, uint32_t bottom);
void  plat_rect_gradx(float x, float y, float w, float h, uint32_t left, uint32_t right);
void  plat_tri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c1, uint32_t c2, uint32_t c3);
void  plat_clip(float x0, float y0, float x1, float y1);   /* recorte (scissor) */
void  plat_clip_off(void);

/* audio (mezclador por software en mixer.c; la plataforma lo vacia en el dispositivo) */
void  plat_audio_pump(void);
#endif
