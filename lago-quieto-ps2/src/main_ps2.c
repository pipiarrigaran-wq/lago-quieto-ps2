/* Lago Quieto - plataforma PlayStation 2 (EE): video gsKit, mando libpad, audio audsrv. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <math.h>
#include <kernel.h>
#include <sifrpc.h>
#include <loadfile.h>
#include <iopcontrol.h>
#include <iopheap.h>
#include <sbv_patches.h>
#include <timer.h>
#include <libpad.h>
#include <audsrv.h>
#include <gsKit.h>
#include <dmaKit.h>
#include <gsToolkit.h>

#include "platform.h"
#include "game.h"
#include "mixer.h"
#include "../assets/assets_index.h"
#include "../assets/audio_index.h"

extern const unsigned char assets_blob[];
extern const unsigned char audio_blob[];
extern unsigned char audsrv_irx[];
extern unsigned int size_audsrv_irx;

#define MAX_TEX 80
static GSGLOBAL *gs;
static GSTEXTURE tex_tab[MAX_TEX];
static int tex_used[MAX_TEX];
static int cur_blend = BLEND_NORMAL;
static unsigned long long last_ticks;
static char pad_buf[256] __attribute__((aligned(64)));
static int pad_ok = 0;
static unsigned prev_held = 0;
static int screen_h = 448;

/* ---- utilidades de color: el GS usa 0x80 como 1.0 ---- */
static u64 gs_col(uint32_t c) {
  unsigned r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, a = (c >> 24) & 255;
  return GS_SETREG_RGBAQ((r + 1) >> 1, (g + 1) >> 1, (b + 1) >> 1, (a + 1) >> 1, 0x00);
}

/* ---- video ---- */
static void init_video(void) {
  gs = gsKit_init_global();
  gs->PSM = GS_PSM_CT16;
  gs->PSMZ = GS_PSMZ_16S;
  gs->ZBuffering = GS_SETTING_OFF;
  gs->DoubleBuffering = GS_SETTING_ON;
  gs->Dithering = GS_SETTING_ON;
  gs->PrimAlphaEnable = GS_SETTING_ON;
  dmaKit_init(D_CTRL_RELE_OFF, D_CTRL_MFD_OFF, D_CTRL_STS_UNSPEC, D_CTRL_STD_OFF, D_CTRL_RCYC_8, 1 << DMA_CHANNEL_GIF);
  dmaKit_chan_init(DMA_CHANNEL_GIF);
  gsKit_init_screen(gs);
  gsKit_TexManager_init(gs);
  gsKit_mode_switch(gs, GS_ONESHOT);
  gsKit_set_test(gs, GS_ZTEST_OFF);
  gsKit_set_clamp(gs, GS_CMODE_CLAMP);
  gsKit_set_primalpha(gs, GS_BLEND_BACK2FRONT, 0);
  screen_h = gs->Height;
}
int plat_screen_h(void) { return screen_h; }

TexH plat_tex_load(int a) {
  const TexAsset *t = &ASSET_TABLE[a];
  for (int i = 1; i < MAX_TEX; i++) {
    if (tex_used[i]) continue;
    GSTEXTURE *T = &tex_tab[i];
    memset(T, 0, sizeof *T);
    T->Width = t->w; T->Height = t->h;
    T->PSM = GS_PSM_T8; T->ClutPSM = GS_PSM_CT32; T->Filter = GS_FILTER_NEAREST;
    T->Clut = memalign(128, gsKit_texture_size_ee(256, 1, GS_PSM_CT32));
    T->Mem = memalign(128, gsKit_texture_size_ee(t->w, t->h, GS_PSM_T8));
    if (!T->Clut || !T->Mem) { printf("sin memoria para la textura %d\n", a); return 0; }
    memcpy(T->Clut, assets_blob + t->off, 1024);
    memcpy(T->Mem, assets_blob + t->off + 1024, (size_t)t->w * t->h);
    T->VramClut = 0; T->Vram = 0;
    tex_used[i] = 1;
    return i;
  }
  printf("demasiadas texturas\n");
  return 0;
}
void plat_tex_free(TexH h) {
  if (h <= 0 || h >= MAX_TEX || !tex_used[h]) return;
  GSTEXTURE *T = &tex_tab[h];
  gsKit_TexManager_free(gs, T);
  free(T->Mem); free(T->Clut);
  tex_used[h] = 0;
}
void plat_blend(int mode) {
  if (mode == cur_blend) return;
  cur_blend = mode;
  if (mode == BLEND_ADD) gsKit_set_primalpha(gs, GS_SETREG_ALPHA(0, 2, 0, 1, 0), 0);   /* Cs*As + Cd */
  else gsKit_set_primalpha(gs, GS_BLEND_BACK2FRONT, 0);
}
void plat_sprite(TexH h, float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh,
                 uint32_t rgba, int flipx, int flipy, int linear) {
  if (h <= 0 || !tex_used[h] || dw <= 0 || dh <= 0) return;
  GSTEXTURE *T = &tex_tab[h];
  T->Filter = linear ? GS_FILTER_LINEAR : GS_FILTER_NEAREST;
  gsKit_TexManager_bind(gs, T);
  float u0 = sx, u1 = sx + sw, v0 = sy, v1 = sy + sh;
  if (flipx) { float t = u0; u0 = u1; u1 = t; }
  if (flipy) { float t = v0; v0 = v1; v1 = t; }
  gsKit_prim_sprite_texture(gs, T, dx, dy, u0, v0, dx + dw, dy + dh, u1, v1, 1, gs_col(rgba));
}
void plat_rect(float x, float y, float w, float h, uint32_t rgba) {
  if (w <= 0 || h <= 0 || (rgba >> 24) == 0) return;
  gsKit_prim_sprite(gs, x, y, x + w, y + h, 1, gs_col(rgba));
}
void plat_rect_grad(float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
  if (w <= 0 || h <= 0) return;
  gsKit_prim_quad_gouraud(gs, x, y, x + w, y, x, y + h, x + w, y + h, 1, gs_col(top), gs_col(top), gs_col(bottom), gs_col(bottom));
}
void plat_rect_gradx(float x, float y, float w, float h, uint32_t left, uint32_t right) {
  if (w <= 0 || h <= 0) return;
  gsKit_prim_quad_gouraud(gs, x, y, x + w, y, x, y + h, x + w, y + h, 1, gs_col(left), gs_col(right), gs_col(left), gs_col(right));
}
void plat_tri(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t c1, uint32_t c2, uint32_t c3) {
  gsKit_prim_triangle_gouraud(gs, x1, y1, x2, y2, x3, y3, 1, gs_col(c1), gs_col(c2), gs_col(c3));
}
void plat_clip(float x0, float y0, float x1, float y1) {
  gsKit_set_scissor(gs, GS_SETREG_SCISSOR((int)x0, (int)x1 - 1, (int)y0, (int)y1 - 1));
}
void plat_clip_off(void) { gsKit_set_scissor(gs, GS_SCISSOR_RESET); }

/* ---- mando ---- */
static void wait_pad(int port, int slot) {
  int s, n = 0;
  do { s = padGetState(port, slot); if (++n > 2000000) break; } while (s != PAD_STATE_STABLE && s != PAD_STATE_FINDCTP1 && s != PAD_STATE_DISCONN);
}
static void init_pad(void) {
  padInit(0);
  if (!padPortOpen(0, 0, pad_buf)) { printf("padPortOpen fallo\n"); return; }
  wait_pad(0, 0);
  int modes = padInfoMode(0, 0, PAD_MODECURID, 0);
  (void)modes;
  /* modo DualShock (analogico) bloqueado, para tener los sticks siempre */
  padSetMainMode(0, 0, PAD_MMODE_DUALSHOCK, PAD_MMODE_LOCK);
  wait_pad(0, 0);
  pad_ok = 1;
}
static float axis(unsigned char v) {
  float f = ((int)v - 128) / 127.0f;
  if (f > -0.18f && f < 0.18f) return 0;           /* zona muerta */
  return f > 1 ? 1 : (f < -1 ? -1 : f);
}
void plat_pad(PadState *p) {
  memset(p, 0, sizeof *p);
  if (!pad_ok) return;
  int st = padGetState(0, 0);
  if (st != PAD_STATE_STABLE && st != PAD_STATE_FINDCTP1) return;
  struct padButtonStatus b;
  if (padRead(0, 0, &b) == 0) return;
  unsigned held = (unsigned)(0xffff ^ b.btns);
  p->held = held; p->pressed = held & ~prev_held; prev_held = held; p->connected = 1;
  if (b.mode >> 4 == PAD_TYPE_DUALSHOCK || (b.mode >> 4) == PAD_TYPE_ANALOG) {
    p->lx = axis(b.ljoy_h); p->ly = axis(b.ljoy_v); p->rx = axis(b.rjoy_h); p->ry = axis(b.rjoy_v);
  }
}

/* ---- audio ---- */
static int audio_ok = 0;
static void init_audio(void) {
  int ret;
  SifExecModuleBuffer(audsrv_irx, size_audsrv_irx, 0, NULL, &ret);
  if (audsrv_init() != 0) { printf("audsrv_init fallo\n"); return; }
  audsrv_fmt_t fmt = { AUDIO_RATE, 16, 1 };
  if (audsrv_set_format(&fmt) != 0) { printf("audsrv_set_format fallo\n"); return; }
  audsrv_set_volume(MAX_VOLUME);
  mix_init(audio_blob);
  audio_ok = 1;
}
void plat_audio_pump(void) {
  if (!audio_ok) return;
  static int16_t buf[1024];
  for (int i = 0; i < 4; i++) {
    if (audsrv_available() < (int)sizeof buf + 512) break;
    mix_render(buf, 1024);
    audsrv_play_audio((const char *)buf, sizeof buf);
  }
}

/* ---- ciclo ---- */
int plat_init(void) {
  SifInitRpc(0);
  while (!SifIopReset("", 0)) {}
  while (!SifIopSync()) {}
  SifInitRpc(0);
  sbv_patch_enable_lmb();
  sbv_patch_disable_prefix_check();
  SifLoadModule("rom0:SIO2MAN", 0, NULL);
  SifLoadModule("rom0:PADMAN", 0, NULL);
  SifLoadModule("rom0:LIBSD", 0, NULL);
  init_video();
  init_pad();
  init_audio();
  last_ticks = cpu_ticks();
  return 1;
}
int plat_begin_frame(float *dt) {
  unsigned long long now = cpu_ticks();
  float d = (float)((double)(now - last_ticks) / 294912000.0);   /* el contador del EE corre a 294.912 MHz */
  last_ticks = now;
  if (d < 0.004f || d > 0.2f) d = 1.0f / 60.0f;
  *dt = d;
  return 1;
}
void plat_end_frame(void) {
  gsKit_queue_exec(gs);
  gsKit_sync_flip(gs);
  gsKit_TexManager_nextFrame(gs);
  cur_blend = BLEND_NORMAL;
  gsKit_set_primalpha(gs, GS_BLEND_BACK2FRONT, 0);
}

int main(void) {
  if (!plat_init()) return 1;
  game_init();
  for (;;) {
    float dt; PadState pad;
    if (!plat_begin_frame(&dt)) break;
    plat_pad(&pad);
    game_update(dt, &pad);
    plat_audio_pump();
    game_draw();
    plat_end_frame();
  }
  return 0;
}
