/* Lago Quieto - logica y dibujo del juego (independiente de la plataforma). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "mixer.h"
#include "script.h"
#include "texts.h"
#include "../assets/assets_index.h"
#include "../assets/audio_index.h"

/* ------------------------------------------------------------------ */
/* constantes                                                          */
/* ------------------------------------------------------------------ */
#define SCR_W 640
#define VIEW_H 360
#define VIEW_Y 6
#define WEB_VIEW_W 1280.0f
#define CHUNK_W 448
#define NSCENES 4

enum { A_LUNA, A_TOMAS, A_NESTOR };
enum { BLK_NONE, BLK_SAY, BLK_CHOICE, BLK_WALK, BLK_WAIT, BLK_VANISH };
enum { F_UI, F_NAME, F_TITLE, F_HAND, F__COUNT };

typedef struct { int visible, facing, has_goal, walking, mode; float x, goal, speed; } Actor;
typedef struct { const HotDef *d; int done; } Hot;
typedef struct { float x, y, vx, vy, r, a, ph, z; } Particle;
typedef struct { float x, y, vy, ph, a, size; } Lantern;
typedef struct { const char *g_dummy; } Dummy;

typedef struct {
  const Glyph *g; int first, count, line, ascent, asset; TexH tex;
} Font;

/* ------------------------------------------------------------------ */
/* estado                                                              */
/* ------------------------------------------------------------------ */
static int scr_h = 448;
static int mode = M_TITLE, mode_before_pause = M_EXPLORE;
static int sc = 0;                       /* escena actual */
static const SceneArt *art;
static float clock_t_ = 0, cam = 0, cam_t = 0, look_x = 0;
static Actor act[3];
static Hot hots[16];
static int nhots = 0;
static int var[V__COUNT];
static int tomas_stays = 1;
static unsigned notes_mask = 0;
static int endings_seen_mask = 0;
static const char *decisions[40];
static int ndecisions = 0;

static PadState P;
static int stick_up_prev, stick_dn_prev, stick_l_prev, stick_r_prev;

static Particle parts[56];
static Lantern lanterns[6];
static int nlanterns = 0;
static int head_on = 0;
static float head_t = 0;

/* texturas */
static TexH tex_of[ASSET_COUNT];
static Font fonts[F__COUNT];
static int assets_ready = 0;

/* dialogo */
static const char *say_text = NULL;
static char say_buf[640];
static int say_who = 0, say_style = 0, say_total = 0;
static float say_rev = 0;
static float mem_t = 0;

/* decisiones */
static const Op *ch_opts[4];
static int ch_n = 0, ch_sel = 0, ch_pc = 0, ch_timed = 0, ch_def = 0;
static float ch_left = 0;

/* guion */
static int pc = -1, script_active = 0, blocked = BLK_NONE, walk_actor = 0;
static float wait_t = 0;
static const Hot *cur_hot = NULL;
static int pending_next = 0;

/* transiciones */
static int trans_phase = 0, trans_start_game = 0, trans_to = 0;
static float trans_t = 0, fade_a = 1.0f, banner_t = 0;

/* final */
static int ending_idx = -1;
static float ending_t = 0;
static int ending_lines_on = 0, ending_ready = 0;

/* varios */
static float toast_t = 0, step_t = 0, ui_t = 0;
static const char *toast_txt = NULL;
static char toast_buf[96];
static int menu_sel = 0, journal_page = 0;
static int mus_voice = -1, amb_wind = -1, amb_water = -1, cur_mus = -1;
static int exit_msg_shown = 0;

/* ------------------------------------------------------------------ */
/* utilidades                                                          */
/* ------------------------------------------------------------------ */
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float rnd(void) { return (float)rand() / (float)RAND_MAX; }

static TexH T(int asset) {
  if (asset < 0 || asset >= ASSET_COUNT) return 0;
  if (!tex_of[asset]) tex_of[asset] = plat_tex_load(asset);
  return tex_of[asset];
}
static void free_tex(int asset) {
  if (asset >= 0 && asset < ASSET_COUNT && tex_of[asset]) { plat_tex_free(tex_of[asset]); tex_of[asset] = 0; }
}
static void free_layer(const LayerInfo *L) { for (int i = 0; i < L->n; i++) free_tex(L->first + i); }
static void free_scene_tex(const SceneArt *a) {
  free_layer(&a->sky); free_layer(&a->far_); free_layer(&a->mid); free_layer(&a->main_); free_layer(&a->fg);
  free_tex(a->sheet_luna); free_tex(a->sheet_tomas); free_tex(a->sheet_nestor);
}

/* ------------------------------------------------------------------ */
/* texto                                                               */
/* ------------------------------------------------------------------ */
static void fonts_setup(void) {
  fonts[F_UI] = (Font){ FONT_UI_GLYPHS, FONT_UI_FIRST, FONT_UI_COUNT, FONT_UI_LINE, FONT_UI_ASCENT, A_FONT_UI, 0 };
  fonts[F_NAME] = (Font){ FONT_NAME_GLYPHS, FONT_NAME_FIRST, FONT_NAME_COUNT, FONT_NAME_LINE, FONT_NAME_ASCENT, A_FONT_NAME, 0 };
  fonts[F_TITLE] = (Font){ FONT_TITLE_GLYPHS, FONT_TITLE_FIRST, FONT_TITLE_COUNT, FONT_TITLE_LINE, FONT_TITLE_ASCENT, A_FONT_TITLE, 0 };
  fonts[F_HAND] = (Font){ FONT_HAND_GLYPHS, FONT_HAND_FIRST, FONT_HAND_COUNT, FONT_HAND_LINE, FONT_HAND_ASCENT, A_FONT_HAND, 0 };
}
static int utf8_next(const char **pp) {
  const unsigned char *p = (const unsigned char *)*pp;
  int c = *p;
  if (!c) return 0;
  if (c < 0x80) { *pp += 1; return c; }
  if ((c & 0xE0) == 0xC0 && p[1]) { *pp += 2; return ((c & 0x1F) << 6) | (p[1] & 0x3F); }
  *pp += 1; return '?';
}
static const Glyph *glyph_of(const Font *f, int cp) {
  if (cp < f->first || cp >= f->first + f->count) cp = '?';
  if (cp < f->first || cp >= f->first + f->count) return NULL;
  return &f->g[cp - f->first];
}
static float text_w(int fi, const char *s, const char *end) {
  const Font *f = &fonts[fi]; float w = 0;
  while (*s && (!end || s < end)) { const Glyph *g = glyph_of(f, utf8_next(&s)); if (g) w += g->adv; }
  return w;
}
/* dibuja hasta `maxcp` codepoints (-1 = todo). Devuelve cuantos dibujo. */
static int text_draw(int fi, float x, float baseline, const char *s, const char *end, uint32_t col, int maxcp) {
  Font *f = &fonts[fi]; int n = 0;
  if (!f->tex) f->tex = T(f->asset);
  while (*s && (!end || s < end)) {
    if (maxcp >= 0 && n >= maxcp) break;
    const Glyph *g = glyph_of(f, utf8_next(&s));
    n++;
    if (!g) continue;
    if (g->w > 0) plat_sprite(f->tex, g->x, g->y, g->w, g->h, floorf(x + g->ox), floorf(baseline + g->oy), g->w, g->h, col, 0, 0, 0);
    x += g->adv;
  }
  return n;
}
static void text_shadow(int fi, float x, float baseline, const char *s, uint32_t col) {
  text_draw(fi, x + 1, baseline + 1, s, NULL, RGBA(0, 0, 0, 200), -1);
  text_draw(fi, x, baseline, s, NULL, col, -1);
}
static void text_center(int fi, float cx, float baseline, const char *s, uint32_t col) {
  text_shadow(fi, cx - text_w(fi, s, NULL) / 2, baseline, s, col);
}
typedef struct { const char *s, *e; } Line;
static int wrap(int fi, const char *s, float maxw, Line *out, int maxlines) {
  int n = 0;
  while (*s && n < maxlines) {
    const char *p = s, *last_space = NULL; float w = 0;
    while (*p) {
      const char *q = p; int cp = utf8_next(&q);
      const Glyph *g = glyph_of(&fonts[fi], cp);
      float adv = g ? g->adv : 0;
      if (w + adv > maxw && last_space) { break; }
      if (w + adv > maxw && !last_space) break;
      if (cp == ' ') last_space = p;
      w += adv; p = q;
    }
    if (!*p) { out[n].s = s; out[n].e = p; n++; break; }
    const char *brk = last_space ? last_space : p;
    out[n].s = s; out[n].e = brk; n++;
    s = brk; while (*s == ' ') s++;
  }
  return n;
}
static int count_cp(const char *s) { int n = 0; while (*s) { utf8_next(&s); n++; } return n; }

/* ------------------------------------------------------------------ */
/* primitivas de dibujo                                                */
/* ------------------------------------------------------------------ */
static void icon(int id, float x, float y, float scale) {
  const short *r = ICON_RECT[id];
  plat_sprite(T(A_ICONS), r[0], r[1], r[2], r[3], x, y, r[2] * scale, r[3] * scale, RGBA(255, 255, 255, 255), 0, 0, 1);
}
static void panel(float x, float y, float w, float h, uint32_t col) {
  plat_rect(x, y, w, h, col);
  plat_rect(x, y, w, 1, RGBA(255, 235, 210, 60));
}
static void glow(float cx, float cy, float r, uint32_t col, int add) {
  if (add) plat_blend(BLEND_ADD);
  plat_sprite(T(A_GLOW), 0, 0, 64, 64, cx - r, cy - r, r * 2, r * 2, col, 0, 0, 1);
  if (add) plat_blend(BLEND_NORMAL);
}
static float sx_(float web_x) { return (web_x - cam) * 0.5f; }   /* mundo web -> pantalla */

/* ------------------------------------------------------------------ */
/* progreso y avisos                                                   */
/* ------------------------------------------------------------------ */
static void toast(const char *t) { toast_txt = t; toast_t = 3.2f; }
static void add_note(int n) {
  if (notes_mask & (1u << n)) return;
  notes_mask |= 1u << n;
  toast(T_NEW_PAGE); mix_play(AU_SFX_NOTE, 0.7f, 0);
}
static int hot_x(const Hot *h) { return h->d->dyn ? (int)act[A_TOMAS].x : h->d->x; }
static int req_left(void) { int n = 0; for (int i = 0; i < nhots; i++) if (hots[i].d->req && !hots[i].done) n++; return n; }

/* ------------------------------------------------------------------ */
/* musica                                                              */
/* ------------------------------------------------------------------ */
static void set_music(int clip) {
  if (clip == cur_mus) return;
  if (mus_voice >= 0) mix_fade_to(mus_voice, 0, 1.2f, 1);
  cur_mus = clip;
  mus_voice = mix_play(clip, 0.0f, 1);
  mix_fade_to(mus_voice, 0.55f, 1.6f, 0);
}
static void set_ambience(int lake, int interior) {
  if (amb_wind < 0) amb_wind = mix_play(AU_AMB_WIND, 0.0f, 1);
  if (amb_water < 0) amb_water = mix_play(AU_AMB_WATER, 0.0f, 1);
  mix_fade_to(amb_wind, interior ? 0.04f : 0.12f, 1.0f, 0);
  mix_fade_to(amb_water, lake ? 0.16f : 0.0f, 1.0f, 0);
}
static int music_for_scene(int s) { return AU_MUS_S1 + s; }

/* ------------------------------------------------------------------ */
/* escenas                                                             */
/* ------------------------------------------------------------------ */
static void init_particles(void) {
  for (int i = 0; i < 56; i++) {
    parts[i].x = rnd() * SCR_W; parts[i].y = rnd() * VIEW_H; parts[i].vx = (rnd() - 0.5f) * 4;
    parts[i].vy = -1 - rnd() * 3; parts[i].r = 1.2f + rnd() * 2.2f; parts[i].a = 0.2f + rnd() * 0.6f;
    parts[i].ph = rnd() * 6; parts[i].z = 0.3f + rnd() * 0.9f;
  }
}
static void load_scene(int s) {
  if (art) free_scene_tex(art);
  sc = s; art = &SCENE_ART[s];
  Actor *l = &act[A_LUNA], *t = &act[A_TOMAS], *n = &act[A_NESTOR];
  l->x = (float)art->spawn; l->facing = 1; l->walking = 0; l->has_goal = 0; l->visible = 1;
  t->visible = 1; t->mode = 0; t->has_goal = 0; t->walking = 0;
  t->x = fmaxf((float)art->min_x - 40, (float)art->spawn - 110);
  n->visible = 0; n->has_goal = 0; n->walking = 0;
  nlanterns = 0; head_on = 0; head_t = 0;
  cam_t = cam = clampf(l->x - WEB_VIEW_W * 0.42f, 0, (float)(art->w - 1280));
  if (s == 2) { t->mode = 1; t->x = 1500; t->facing = 1; }
  if (s == 3) {
    l->x = 1000; l->facing = 1; t->mode = 1; t->x = 910; t->facing = 1;
    cam_t = cam = clampf(l->x - WEB_VIEW_W * 0.5f, 0, (float)(art->w - 1280));
  }
  nhots = 0;
  for (int i = 0; i < HOT_COUNT && nhots < 16; i++)
    if (HOT_DEFS[i].scene == s) { hots[nhots].d = &HOT_DEFS[i]; hots[nhots].done = 0; nhots++; }
  init_particles();
  set_music(music_for_scene(s)); set_ambience(art->lake, art->interior);
  exit_msg_shown = 0;
}

static void new_game(void) {
  memset(var, 0, sizeof var);
  notes_mask = 0; ndecisions = 0; tomas_stays = 1; ending_idx = -1; ending_ready = 0;
  pending_next = 0; script_active = 0; pc = -1; blocked = BLK_NONE; cur_hot = NULL;
  act[A_TOMAS].mode = 0; act[A_TOMAS].has_goal = 0;
  load_scene(0);
}

/* ------------------------------------------------------------------ */
/* guion                                                               */
/* ------------------------------------------------------------------ */
static void start_script(int idx, const Hot *h) {
  pc = idx; script_active = 1; blocked = BLK_NONE; cur_hot = h;
  if (mode != M_TRANS) mode = M_BUSY;
}
static void say_begin(const Op *o) {
  say_who = o->a; say_style = o->x;
  const char *src = o->s;
  const char *tag = strstr(src, "@REQ");
  if (tag) {
    char tmp[200]; tmp[0] = 0; int first = 1;
    for (int i = 0; i < nhots; i++) {
      if (!(hots[i].d->req && !hots[i].done)) continue;
      if (!first) strncat(tmp, " y ", sizeof tmp - strlen(tmp) - 1);
      first = 0;
      char low[80]; int k = 0;
      for (const char *c = hots[i].d->label; *c && k < 78; c++) low[k++] = (*c >= 'A' && *c <= 'Z') ? *c + 32 : *c;
      low[k] = 0; strncat(tmp, low, sizeof tmp - strlen(tmp) - 1);
    }
    size_t pre = (size_t)(tag - src);
    snprintf(say_buf, sizeof say_buf, "%.*s%s%s", (int)pre, src, tmp, tag + 4);
    say_text = say_buf;
  } else say_text = src;
  say_total = count_cp(say_text); say_rev = 0;
  blocked = BLK_SAY; mode = M_TALK;
}
static int cond_eval(int c) {
  switch (c) {
    case COND_REQLEFT: return req_left() > 0;
    case COND_CONFESSED: return var[V_CONFESSED] != 0;
    case COND_NOTCONFESSED: return var[V_CONFESSED] == 0;
    case COND_STOPPED: return var[V_STOPPED] != 0;
    case COND_READNOLIE: return var[V_READ] && !var[V_LIE];
    case COND_NOTREAD: return !var[V_READ];
    case COND_LETTERALONELIE: return var[V_LETTER] == 2 && var[V_LIE];
    case COND_LETTERUNOPENED: return var[V_LETTER] == 3;
    case COND_TOMASSTAYS: return tomas_stays;
    case COND_STAYSSTOPPED: return tomas_stays && var[V_STOPPED];
    case COND_TRUSTHIGH: return var[V_TRUST] >= 3;
    case COND_MEETEMBRACE: return var[V_DADMEET] == 1;
    case COND_MEETBOUNDARY: return var[V_DADMEET] == 2;
  }
  return 0;
}
static int compute_ending(void) {
  if (!tomas_stays) return 4;
  int dad_in = var[V_DADMEET] == 1 || var[V_DADMEET] == 2;
  if (var[V_CONFESSED] && var[V_TRUST] >= 3 && dad_in && !var[V_EXPOSED]) return 0;
  if (var[V_DADMEET] == 3 && var[V_TRUST] >= 2) return 1;
  if (var[V_CONFESSED] && dad_in) return 2;
  return 3;
}
static void release_lanterns(int n) {
  for (int i = 0; i < n && nlanterns < 6; i++) {
    Lantern *l = &lanterns[nlanterns++];
    l->x = act[A_LUNA].x - 60 + i * 70 + (rnd() * 20 - 10); l->y = (float)art->gy - 130; l->vy = -(14 + rnd() * 10);
    l->ph = rnd() * 6; l->a = 0; l->size = 1.0f - i * 0.05f;
  }
  mix_play(AU_SFX_LANTERN, 0.8f, 0);
}
static void finish(int e) {
  if (e < 0) e = 0;
  ending_idx = e; endings_seen_mask |= 1 << e; ending_t = 0; ending_lines_on = 0; ending_ready = 0;
  mode = M_ENDING; script_active = 0; blocked = BLK_NONE;
  set_music(ENDING_TEXTS[e].sad ? AU_MUS_SAD : AU_MUS_GOOD);
}
static void begin_transition(int to, int start_game) {
  mode = M_TRANS; trans_phase = 0; trans_t = 0; trans_to = to; trans_start_game = start_game;
}
static void do_call(const Op *o) {
  Actor *t = &act[A_TOMAS], *n = &act[A_NESTOR];
  switch (o->a) {
    case CALL_NEXT_SCENE: pending_next = 1; break;
    case CALL_TOMAS_LEAVE: t->mode = 2; t->goal = -400; t->speed = 70; t->has_goal = 1; break;
    case CALL_TOMAS_RETURN: t->has_goal = 0; t->mode = 0; t->walking = 0; t->facing = 1; break;
    case CALL_TOMAS_VANISH: t->speed = 150; t->has_goal = 1; t->goal = -400; blocked = BLK_VANISH; break;
    case CALL_SFX_ENGINE: mix_play(AU_SFX_ENGINE, 0.8f, 0); break;
    case CALL_DECIDE_STAY: tomas_stays = var[V_STOPPED] || var[V_TRUST] >= 1; t->visible = tomas_stays; break;
    case CALL_TOMAS_ARRIVE: t->visible = 1; t->mode = 1; t->x = 330; t->facing = 1; break;
    case CALL_LANTERNS: release_lanterns(o->b); break;
    case CALL_HEAD_ON: head_on = 1; break;
    case CALL_HEAD_OFF: head_on = 0; break;
    case CALL_NESTOR_ENTER: n->x = 420; n->facing = 1; n->visible = 1; break;
    case CALL_NESTOR_LEAVE: n->facing = -1; n->goal = 380; n->speed = 70; n->has_goal = 1; walk_actor = A_NESTOR; blocked = BLK_WALK; break;
    case CALL_LANTERNS_MEET: release_lanterns(var[V_DADMEET] == 3 ? 2 : 3); break;
    case CALL_FINISH_ENDING: finish(o->b); break;
    case CALL_FINISH_COMPUTED: finish(compute_ending()); break;
  }
}
static void script_end(void) {
  script_active = 0; pc = -1; blocked = BLK_NONE;
  if (cur_hot && !cur_hot->d->exit) ((Hot *)cur_hot)->done = 1;
  cur_hot = NULL;
  if (mode != M_ENDING) mode = M_EXPLORE;
  if (pending_next) { pending_next = 0; begin_transition(sc + 1, 0); }
}
static void script_run(void) {
  int guard = 0;
  while (script_active && blocked == BLK_NONE && guard++ < 400) {
    const Op *o = &SCRIPT_OPS[pc];
    switch (o->op) {
      case OP_END: script_end(); return;
      case OP_SAY: pc++; say_begin(o); return;
      case OP_CHOICE:
        ch_n = o->a; ch_pc = pc; ch_timed = o->b; ch_def = o->c; ch_sel = 0; ch_left = (float)o->b;
        for (int i = 0; i < ch_n && i < 4; i++) ch_opts[i] = &SCRIPT_OPS[pc + 1 + i];
        blocked = BLK_CHOICE; mode = M_CHOICE; return;
      case OP_SET:
        if (o->b) var[o->a] += o->c; else var[o->a] = o->c;
        pc++; break;
      case OP_IF: pc = cond_eval(o->a) ? pc + 1 : o->b; break;
      case OP_JMP: pc = o->b; break;
      case OP_NOTE: add_note(o->a); pc++; break;
      case OP_CALL: pc++; do_call(o); break;
      case OP_WALK: {
        Actor *a = &act[o->a]; a->goal = (float)o->b; a->speed = (float)o->c; a->has_goal = 1;
        walk_actor = o->a; blocked = BLK_WALK; pc++; return; }
      case OP_WAIT: wait_t = o->a / 1000.0f; blocked = BLK_WAIT; pc++; return;
      default: pc++; break;
    }
  }
}
static void choice_pick(int i) {
  if (i < 0 || i >= ch_n) return;
  const Op *o = ch_opts[i];
  var[V_TRUST] += o->a;
  if (o->s2 && ndecisions < 40) decisions[ndecisions++] = o->s2;
  if (o->s3) { toast(o->s3); mix_play(AU_SFX_RIPPLE, 0.7f, 0); }
  mix_play(AU_SFX_PICK, 0.7f, 0);
  pc = o->b; blocked = BLK_NONE; mode = M_BUSY;
}

/* ------------------------------------------------------------------ */
/* actores                                                             */
/* ------------------------------------------------------------------ */
static void step_actor(Actor *a, float dt) {
  if (!a->has_goal) return;
  float d = a->goal - a->x;
  if (fabsf(d) < 4) { a->has_goal = 0; a->walking = 0; return; }
  a->facing = d > 0 ? 1 : -1;
  float s = a->speed * dt;
  a->x += (d > 0 ? 1 : -1) * (fabsf(d) < s ? fabsf(d) : s);
  a->walking = 1;
}
static void update_blocks(float dt) {
  if (!script_active) return;
  if (blocked == BLK_WALK) { if (!act[walk_actor].has_goal) { if (walk_actor == A_NESTOR && act[A_NESTOR].x < 400) act[A_NESTOR].visible = 0; blocked = BLK_NONE; } }
  else if (blocked == BLK_WAIT) { wait_t -= dt; if (wait_t <= 0) blocked = BLK_NONE; }
  else if (blocked == BLK_VANISH) {
    if (act[A_TOMAS].x < art->min_x - 60) { act[A_TOMAS].visible = 0; act[A_TOMAS].has_goal = 0; blocked = BLK_NONE; }
  }
}

/* ------------------------------------------------------------------ */
/* entrada                                                             */
/* ------------------------------------------------------------------ */
static int pressed(unsigned b) { return (P.pressed & b) != 0; }
static int held(unsigned b) { return (P.held & b) != 0; }

static float walk_axis(void) {
  float a = P.lx;
  if (fabsf(a) < 0.25f) a = 0;
  if (held(BTN_LEFT)) a = -1;
  if (held(BTN_RIGHT)) a = 1;
  return a;
}
static int nav_edge(int *prev, int cond) { int r = cond && !*prev; *prev = cond; return r; }

static const Hot *nearest_hot(float maxd) {
  const Hot *best = NULL; float bd = maxd;
  for (int i = 0; i < nhots; i++) {
    if (hots[i].done && !hots[i].d->exit) continue;
    float d = fabsf((float)hot_x(&hots[i]) - act[A_LUNA].x);
    if (d < bd) { bd = d; best = &hots[i]; }
  }
  return best;
}

/* ------------------------------------------------------------------ */
/* actualizacion                                                       */
/* ------------------------------------------------------------------ */
static void update_world(float dt, int explore_input) {
  Actor *l = &act[A_LUNA], *t = &act[A_TOMAS];
  clock_t_ += dt;
  float ax = 0;
  if (explore_input) ax = walk_axis();
  if (ax != 0) {
    float sp = 230.0f * fmaxf(0.45f, fabsf(ax));
    l->x = clampf(l->x + (ax > 0 ? 1 : -1) * sp * dt, (float)art->min_x, (float)art->max_x);
    l->facing = ax > 0 ? 1 : -1; l->walking = 1;
  } else if (!l->has_goal) l->walking = 0;
  step_actor(l, dt); step_actor(&act[A_NESTOR], dt); step_actor(t, dt);
  if (t->mode == 0 && !t->has_goal) {
    float want = clampf(l->x - l->facing * 95.0f, (float)art->min_x - 40, (float)art->max_x + 40), d = want - t->x;
    if (fabsf(d) > 14) {
      float sp = fminf(230.0f, fmaxf(60.0f, fabsf(d) * 3.2f) * (fabsf(d) > 120 ? 1.5f : 1.0f));
      t->x += (d > 0 ? 1 : -1) * sp * dt; t->facing = d > 0 ? 1 : -1; t->walking = 1;
    } else { t->walking = 0; t->facing = l->x >= t->x ? 1 : -1; }
  }
  if (l->walking) {
    step_t -= dt;
    if (step_t <= 0) { step_t = 0.38f; mix_play((art->lake && l->x > 720) ? AU_SFX_STEP_WOOD : AU_SFX_STEP_GRASS, 0.5f, 0); }
  } else step_t = 0.05f;
  float lead = (sc == 3 ? 0.5f : 0.42f);
  cam_t = clampf(l->x - WEB_VIEW_W * lead + look_x, 0, (float)(art->w - 1280));
  cam += (cam_t - cam) * fminf(1.0f, dt * 4.0f);
  for (int i = 0; i < 56; i++) {
    Particle *p = &parts[i];
    p->x += (p->vx + sinf(clock_t_ * 0.6f + p->ph) * 3) * dt * p->z; p->y += p->vy * dt;
    if (p->y < -6) { p->y = VIEW_H + 6; p->x = rnd() * SCR_W; }
    if (p->x < -6) p->x = SCR_W + 6;
    if (p->x > SCR_W + 6) p->x = -6;
  }
  for (int i = 0; i < nlanterns; i++) {
    Lantern *q = &lanterns[i];
    q->y += q->vy * dt; q->x += sinf(clock_t_ * 0.7f + q->ph) * 8 * dt; q->vy -= 1.5f * dt; q->a = fminf(1.0f, q->a + dt * 0.8f);
  }
  head_t = head_on ? fminf(1, head_t + dt * 0.5f) : fmaxf(0, head_t - dt * 0.6f);
  if (toast_t > 0) toast_t -= dt;
  look_x = lerpf(look_x, explore_input ? P.rx * 90.0f : 0, fminf(1, dt * 3));
}

static void update_title(float dt) {
  clock_t_ += dt; ui_t += dt;
  cam_t = (sinf(clock_t_ * 0.05f) * 0.5f + 0.5f) * (float)(art->w - 1280);
  cam += (cam_t - cam) * fminf(1, dt);
  act[A_LUNA].x = cam + 700; act[A_LUNA].walking = 0; act[A_TOMAS].x = act[A_LUNA].x - 90; act[A_TOMAS].walking = 0;
  act[A_TOMAS].mode = 1;
  for (int i = 0; i < 56; i++) {
    parts[i].y += parts[i].vy * dt; if (parts[i].y < -6) { parts[i].y = VIEW_H + 6; parts[i].x = rnd() * SCR_W; }
  }
  int up = nav_edge(&stick_up_prev, P.ly < -0.5f) || pressed(BTN_UP);
  int dn = nav_edge(&stick_dn_prev, P.ly > 0.5f) || pressed(BTN_DOWN);
  if (up || dn) { menu_sel = 1 - menu_sel; mix_play(AU_SFX_CLICK, 0.5f, 0); }
  if (pressed(BTN_CROSS) || pressed(BTN_START)) {
    if (menu_sel == 0) begin_transition(0, 1);
    else { mode = M_CONTROLS; }
    mix_play(AU_SFX_PICK, 0.6f, 0);
  }
}

static void update_talk(float dt) {
  float speed = held(BTN_SQUARE) ? 220.0f : 55.0f;
  if (say_rev < say_total) {
    say_rev += dt * speed;
    if (say_rev > say_total) say_rev = (float)say_total;
  }
  if (pressed(BTN_CROSS) || pressed(BTN_CIRCLE)) {
    if (say_rev < say_total) say_rev = (float)say_total;
    else { blocked = BLK_NONE; mode = M_BUSY; mix_play(AU_SFX_CLICK, 0.35f, 0); }
  }
  if (say_style == ST_MEMORY) mem_t = fminf(1, mem_t + dt * 1.5f);
}

static void update_choice(float dt) {
  int up = nav_edge(&stick_up_prev, P.ly < -0.5f) || pressed(BTN_UP);
  int dn = nav_edge(&stick_dn_prev, P.ly > 0.5f) || pressed(BTN_DOWN);
  if (up && ch_sel > 0) { ch_sel--; mix_play(AU_SFX_CLICK, 0.4f, 0); }
  if (dn && ch_sel < ch_n - 1) { ch_sel++; mix_play(AU_SFX_CLICK, 0.4f, 0); }
  if (pressed(BTN_CROSS)) { choice_pick(ch_sel); return; }
  if (pressed(BTN_TRIANGLE) && ch_n > 0) { choice_pick(0); return; }
  if (pressed(BTN_CIRCLE) && ch_n > 1) { choice_pick(1); return; }
  if (pressed(BTN_SQUARE) && ch_n > 2) { choice_pick(2); return; }
  if (ch_timed) { ch_left -= dt; if (ch_left <= 0) choice_pick(ch_def); }
}

static void update_trans(float dt) {
  trans_t += dt;
  if (trans_phase == 0) {
    fade_a = fminf(1, trans_t / 0.95f);
    if (trans_t >= 0.95f) {
      if (trans_start_game) new_game(); else load_scene(trans_to);
      trans_phase = 1; trans_t = 0; mem_t = 0;
    }
  } else if (trans_phase == 1) {
    fade_a = 1 - fminf(1, trans_t / 0.95f);
    if (trans_t >= 0.95f) { trans_phase = 2; trans_t = 0; banner_t = 0; }
  } else {
    banner_t += dt;
    if (banner_t >= 3.4f) {
      mode = M_EXPLORE; fade_a = 0;
      if (INTRO_START[sc] >= 0) start_script(INTRO_START[sc], NULL);
    }
  }
  update_world(dt, 0);
}

static void update_ending(float dt) {
  ending_t += dt;
  int want = (int)(ending_t / 2.6f);
  if (want > 4) want = 4;
  ending_lines_on = want;
  if (ending_t > 4 * 2.6f + 2.4f) ending_ready = 1;
  if (ending_ready && (pressed(BTN_CROSS) || pressed(BTN_START))) {
    mode = M_TITLE; menu_sel = 0; fade_a = 0;
    if (art != &SCENE_ART[0]) load_scene(0);
    act[A_TOMAS].mode = 1; nlanterns = 0;
    set_music(AU_MUS_S1);
  }
  update_world(dt, 0);
}

void game_update(float dt, const PadState *pad) {
  P = *pad;
  if (dt > 0.05f) dt = 0.05f;
  mix_update(dt);
  ui_t += dt;
  switch (mode) {
    case M_TITLE: update_title(dt); break;
    case M_CONTROLS:
      clock_t_ += dt;
      if (pressed(BTN_CROSS) || pressed(BTN_CIRCLE) || pressed(BTN_START) || pressed(BTN_SELECT)) {
        mode = mode_before_pause == M_PAUSE ? M_PAUSE : M_TITLE; mode_before_pause = M_EXPLORE;
      }
      break;
    case M_PAUSE: {
      clock_t_ += dt;
      int up = nav_edge(&stick_up_prev, P.ly < -0.5f) || pressed(BTN_UP);
      int dn = nav_edge(&stick_dn_prev, P.ly > 0.5f) || pressed(BTN_DOWN);
      if (up || dn) menu_sel = (menu_sel + 1) % 3;
      if (pressed(BTN_START) || (pressed(BTN_CROSS) && menu_sel == 0)) { mode = mode_before_pause; mix_set_master(1.0f); }
      else if (pressed(BTN_CROSS) && menu_sel == 1) { mode_before_pause = M_PAUSE; mode = M_CONTROLS; }
      else if (pressed(BTN_CROSS) && menu_sel == 2) { mode = M_TITLE; menu_sel = 0; mix_set_master(1.0f); load_scene(0); act[A_TOMAS].mode = 1; script_active = 0; }
      break; }
    case M_EXPLORE: {
      update_world(dt, 1);
      if (pressed(BTN_START)) { mode_before_pause = M_EXPLORE; mode = M_PAUSE; menu_sel = 0; mix_set_master(0.5f); break; }
      if (pressed(BTN_TRIANGLE)) { mode = M_JOURNAL; journal_page = 0; break; }
      if (pressed(BTN_CROSS) || pressed(BTN_CIRCLE)) {
        const Hot *h = nearest_hot(110);
        if (h && !script_active) {
          int dx = hot_x(h) - (int)act[A_LUNA].x; if (abs(dx) > 6) act[A_LUNA].facing = dx > 0 ? 1 : -1;
          act[A_LUNA].walking = 0;
          start_script(h->d->start, h);
        }
      }
      break; }
    case M_JOURNAL: {
      update_world(dt, 0);
      int total = 0; for (int i = 0; i < 8; i++) if (notes_mask & (1u << i)) total++;
      int pages = (total + 3) / 4; if (pages < 1) pages = 1;
      if (pressed(BTN_R1) || pressed(BTN_DOWN)) journal_page = (journal_page + 1) % pages;
      if (pressed(BTN_L1) || pressed(BTN_UP)) journal_page = (journal_page + pages - 1) % pages;
      if (pressed(BTN_TRIANGLE) || pressed(BTN_CIRCLE) || pressed(BTN_CROSS) || pressed(BTN_START)) mode = M_EXPLORE;
      break; }
    case M_TALK:
      update_world(dt, 0); update_talk(dt);
      if (pressed(BTN_START)) { mode_before_pause = M_TALK; mode = M_PAUSE; menu_sel = 0; mix_set_master(0.5f); }
      break;
    case M_CHOICE:
      update_world(dt, 0); update_choice(dt);
      if (pressed(BTN_START) && mode == M_CHOICE) { mode_before_pause = M_CHOICE; mode = M_PAUSE; menu_sel = 0; mix_set_master(0.5f); }
      break;
    case M_BUSY: update_world(dt, 0); break;
    case M_TRANS: update_trans(dt); break;
    case M_ENDING: update_ending(dt); break;
  }
  if (mode != M_TRANS && fade_a > 0) fade_a = fmaxf(0, fade_a - dt * 1.4f);
  if (mode != M_TALK && mode != M_BUSY && mem_t > 0 && mode != M_PAUSE) mem_t = fmaxf(0, mem_t - dt * 1.2f);
  if (mode == M_BUSY || script_active) { update_blocks(dt); if (script_active && blocked == BLK_NONE) script_run(); }
  if (mode == M_BUSY && !script_active) mode = M_EXPLORE;
}

/* ------------------------------------------------------------------ */
/* dibujo de la escena                                                 */
/* ------------------------------------------------------------------ */
static void draw_layer(const LayerInfo *L, float par, int linear, uint32_t col, int vflip, float v0, float v1, float dy, float dh) {
  float pp = 0.5f / L->scale;
  for (int i = 0; i < L->n; i++) {
    float tx0 = (float)(i * CHUNK_W), tw = (i == L->n - 1) ? (float)(L->w - i * CHUNK_W) : (float)CHUNK_W;
    float dx0 = tx0 * pp - cam * par * 0.5f, dw = tw * pp, dx1 = dx0 + dw;
    if (dx1 <= 0 || dx0 >= SCR_W) continue;
    float vx0 = fmaxf(0, dx0), vx1 = fminf((float)SCR_W, dx1);
    float u0 = (vx0 - dx0) / pp, u1 = (vx1 - dx0) / pp;
    plat_sprite(T(L->first + i), u0, v0, u1 - u0, v1 - v0, vx0, dy, vx1 - vx0, dh, col, 0, vflip, linear);
  }
}
static void draw_full(const LayerInfo *L, float par, int linear, uint32_t col) {
  float pp = 0.5f / L->scale;
  draw_layer(L, par, linear, col, 0, 0, (float)L->h, (float)VIEW_Y, L->h * pp);
}
static void draw_sky(void) {
  const LayerInfo *L = &art->sky;
  plat_sprite(T(L->first), 0, 0, (float)L->w, (float)L->h, 0, (float)VIEW_Y, (float)SCR_W, (float)VIEW_H, RGBA(255, 255, 255, 255), 0, 0, 1);
}
static void draw_water(void) {
  float hy = art->hy * 0.5f + VIEW_Y, bottom = (float)(VIEW_Y + VIEW_H);
  uint32_t top = art->night ? RGBA(26, 38, 80, 255) : RGBA(140, 117, 150, 255);
  uint32_t mid = art->night ? RGBA(16, 24, 52, 255) : RGBA(58, 58, 102, 255);
  uint32_t bot = art->night ? RGBA(5, 10, 22, 255) : RGBA(16, 26, 52, 255);
  plat_rect_grad(0, hy, SCR_W, (bottom - hy) * 0.45f, top, mid);
  plat_rect_grad(0, hy + (bottom - hy) * 0.45f, SCR_W, (bottom - hy) * 0.55f, mid, bot);
  /* reflejos de las siluetas lejanas */
  float depth = 115.0f;
  const LayerInfo *rl[2] = { &art->far_, &art->mid };
  float rp[2] = { art->far_.p, art->mid.p };
  for (int k = 0; k < 2; k++) {
    const LayerInfo *L = rl[k];
    if (!L->n) continue;
    float pp = 0.5f / L->scale, ht = hy - VIEW_Y;
    draw_layer(L, rp[k], 1, RGBA(255, 255, 255, 150), 1, (ht - depth) / pp, ht / pp, hy, depth);
  }
  plat_rect_grad(0, hy, SCR_W, depth, art->night ? RGBA(20, 30, 62, 0) : RGBA(120, 100, 140, 0), mid);
  /* brillo de la luna / sol y ondas */
  plat_blend(BLEND_ADD);
  for (int i = 0; i < 20; i++) {
    float w = (8 + i * 2.2f) * (0.7f + 0.3f * sinf(clock_t_ * 2 + i));
    plat_rect(art->sun_x * 0.5f - cam * 0.05f - w / 2, hy + 3 + i * 4.5f, w, 1.4f, art->night ? RGBA(200, 215, 255, 30 - i) : RGBA(255, 200, 170, 32 - i));
  }
  for (int i = 0; i < 16; i++) {
    float a = 14 + 24 * fmaxf(0, sinf(clock_t_ * 1.2f + i * 1.7f));
    float x = fmodf(i * 97.0f + sinf(clock_t_ * 0.4f + i) * 8, (float)SCR_W);
    plat_rect(x, hy + 10 + fmodf(i * 37.0f, bottom - hy - 14), 20 + (i % 5) * 9, 1, RGBA(180, 200, 255, (int)a));
  }
  plat_blend(BLEND_NORMAL);
  for (int i = 0; i < nlanterns; i++) {
    float lx = sx_(lanterns[i].x);
    glow(lx, hy + (bottom - hy) * 0.5f, 70, RGBA(255, 150, 70, (int)(60 * lanterns[i].a)), 1);
  }
}
static void draw_actor(int ai) {
  Actor *a = &act[ai];
  if (!a->visible) return;
  float sx = sx_(a->x);
  if (sx < -80 || sx > SCR_W + 80) return;
  float gy = art->gy * 0.5f + VIEW_Y;
  plat_sprite(T(A_GLOW), 0, 0, 64, 64, sx - 24, gy - 5, 48, 10, RGBA(0, 0, 0, art->night ? 120 : 90), 0, 0, 1);
  int sheet = ai == A_LUNA ? art->sheet_luna : (ai == A_TOMAS ? art->sheet_tomas : art->sheet_nestor);
  if (sheet < 0) return;
  int frame = 0;
  if (a->walking) {
    float ph = clock_t_ * 9.5f + (ai == A_TOMAS ? 1.3f : 0);
    frame = 1 + ((int)(ph / 6.2831853f * 8.0f) & 7);
  }
  float u = (float)((frame % 3) * 96), v = (float)((frame / 3) * 144);
  plat_sprite(T(sheet), u, v, 96, 144, floorf(sx - 48), floorf(gy - 139), 96, 144, RGBA(255, 255, 255, 255), a->facing < 0, 0, 0);
}
static void draw_lantern(const Lantern *l) {
  float x = sx_(l->x), y = l->y * 0.5f + VIEW_Y, s = l->size;
  glow(x, y, 62 * s, RGBA(255, 170, 80, (int)(150 * l->a)), 1);
  uint32_t t = RGBA(255, 227, 161, (int)(255 * l->a)), b = RGBA(255, 159, 74, (int)(255 * l->a));
  float w0 = 9 * s, w1 = 13 * s, h = 17 * s;
  plat_tri(x - w0, y - h, x + w0, y - h, x - w1, y + h, t, t, b);
  plat_tri(x + w0, y - h, x + w1, y + h, x - w1, y + h, t, b, b);
}
static void draw_hot_markers(int labels) {
  for (int i = 0; i < nhots; i++) {
    const Hot *h = &hots[i];
    if (h->done && !h->d->exit) continue;
    int dim = h->d->exit && req_left() > 0;
    float x = sx_((float)hot_x(h)), y = h->d->y * 0.5f + VIEW_Y;
    if (x < -20 || x > SCR_W + 20) continue;
    float pr = 6 + sinf(clock_t_ * 3 + h->d->x) * 1.2f;
    int a = dim ? 90 : 220;
    if (!labels) { glow(x, y, pr * 2.6f, RGBA(255, 238, 200, a / 2), 1);
    glow(x, y, pr, RGBA(255, 250, 235, a), 1); }
    if (labels && mode == M_EXPLORE && fabsf((float)hot_x(h) - act[A_LUNA].x) < 150) {
      const Hot *nh = nearest_hot(110);
      float by = y - 18;
      float lw = text_w(F_HAND, h->d->label, NULL), lx = clampf(x, lw / 2 + 10, SCR_W - lw / 2 - 10);
      text_center(F_HAND, lx, by, h->d->label, RGBA(255, 242, 216, 255));
      if (nh == h) { icon(ICON_BTN_X, x - 11, by + 4, 0.8f); }
    }
  }
}
static void draw_scene(void) {
  plat_clip(0, (float)VIEW_Y, (float)SCR_W, (float)(VIEW_Y + VIEW_H));
  if (art->has_sky) draw_sky(); else plat_rect(0, VIEW_Y, SCR_W, VIEW_H, RGBA(26, 16, 11, 255));
  if (art->has_far) draw_full(&art->far_, art->far_.p, 1, RGBA(255, 255, 255, 255));
  if (art->has_mid) draw_full(&art->mid, art->mid.p, 0, RGBA(255, 255, 255, 255));
  if (art->lake) draw_water();
  if (art->rays) {
    plat_blend(BLEND_ADD);
    float ox = art->sun_x * 0.5f - cam * 0.06f, oy = art->sun_y * 0.5f + VIEW_Y;
    for (int i = 0; i < 7; i++) {
      float a = 0.2f + i * 0.16f + sinf(clock_t_ * 0.3f + i) * 0.03f, w = 45;
      int al = 9 + (int)(5 * sinf(clock_t_ * 0.7f + i * 2));
      uint32_t c0 = RGBA(255, 205, 130, al), c1 = RGBA(255, 205, 130, 0);
      plat_tri(ox, oy, ox + cosf(a) * 800 - w, oy + sinf(a) * 800, ox + cosf(a) * 800 + w, oy + sinf(a) * 800, c0, c1, c1);
    }
    plat_blend(BLEND_NORMAL);
  }
  draw_full(&art->main_, 1.0f, art->interior ? 0 : 0, RGBA(255, 255, 255, 255));
  if (art->interior) {
    float fl = 0.85f + sinf(clock_t_ * 7) * 0.05f + sinf(clock_t_ * 11.3f) * 0.04f;
    glow(sx_(1401), 470 * 0.5f + VIEW_Y, 130 * fl, RGBA(255, 170, 90, 90), 1);
    glow(sx_(1705), 545 * 0.5f + VIEW_Y, 105 * fl, RGBA(255, 120, 40, 100), 1);
  }
  if (head_t > 0.01f) {
    plat_blend(BLEND_ADD);
    float hx = (160 + head_t * 460) * 0.5f - cam * 0.5f * 0 + 0;
    float x0 = sx_(160 + head_t * 460);
    (void)hx;
    for (int k = -1; k <= 1; k += 2) {
      uint32_t c0 = RGBA(255, 240, 200, (int)(90 * head_t)), c1 = RGBA(255, 240, 200, 0);
      float y0 = 470 * 0.5f + VIEW_Y + k * 7;
      plat_tri(x0, y0, x0 + 260, y0 - 80 + k * 20, x0 + 260, y0 + 125 + k * 20, c0, c1, c1);
    }
    plat_blend(BLEND_NORMAL);
  }
  /* personajes de atras hacia adelante */
  int order[3] = { 0, 1, 2 };
  for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++)
    if (act[order[j]].x < act[order[i]].x) { int t = order[i]; order[i] = order[j]; order[j] = t; }
  for (int i = 0; i < 3; i++) draw_actor(order[i]);
  for (int i = 0; i < nlanterns; i++) draw_lantern(&lanterns[i]);
  if (mode != M_TITLE) draw_hot_markers(0);
  if (art->has_fg) draw_full(&art->fg, art->fg.p, 1, RGBA(255, 255, 255, 255));
  if (mode != M_TITLE) draw_hot_markers(1);
  plat_blend(BLEND_ADD);
  for (int i = 0; i < 56; i++) {
    Particle *p = &parts[i];
    float tw = art->lake ? 0.5f + 0.5f * sinf(clock_t_ * 3 + p->ph) : 1.0f;
    uint32_t c = art->lake ? RGBA(190, 255, 150, (int)(p->a * tw * 150)) : RGBA(255, 225, 170, (int)(p->a * 110));
    plat_sprite(T(A_GLOW), 0, 0, 64, 64, p->x - p->r * 1.6f, p->y + VIEW_Y - p->r * 1.6f, p->r * 3.2f, p->r * 3.2f, c, 0, 0, 1);
  }
  plat_blend(BLEND_NORMAL);
  /* niebla baja */
  for (int i = 0; i < 4; i++) {
    float fx = fmodf(clock_t_ * (3 + i * 1.5f) + i * 200, SCR_W + 300) - 150;
    glow(fx, art->gy * 0.5f + VIEW_Y + 10 + i * 9, 150, art->night ? RGBA(120, 140, 200, 14) : RGBA(255, 220, 190, 16), 0);
  }
  /* gradacion de color y vineta */
  uint32_t tint = art->tint_rgba;
  int ta = (int)((tint >> 24) & 0xFF) * 2;
  plat_rect(0, VIEW_Y, SCR_W, VIEW_H, (tint & 0x00FFFFFF) | ((uint32_t)(ta > 255 ? 255 : ta) << 24));
  if (art->night) plat_rect(0, VIEW_Y, SCR_W, VIEW_H, RGBA(0, 4, 24, 70));
  plat_rect_grad(0, VIEW_Y, SCR_W, 70, RGBA(0, 0, 0, 80), RGBA(0, 0, 0, 0));
  plat_rect_grad(0, VIEW_Y + VIEW_H - 70, SCR_W, 70, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 90));
  plat_rect_gradx(0, VIEW_Y, 90, VIEW_H, RGBA(0, 0, 0, 90), RGBA(0, 0, 0, 0));
  plat_rect_gradx(SCR_W - 90, VIEW_Y, 90, VIEW_H, RGBA(0, 0, 0, 0), RGBA(0, 0, 0, 90));
  if (mem_t > 0.01f) {
    plat_rect(0, VIEW_Y, SCR_W, VIEW_H, RGBA(150, 100, 50, (int)(mem_t * 90)));
    plat_rect_grad(0, VIEW_Y, SCR_W, VIEW_H, RGBA(255, 220, 160, (int)(mem_t * 25)), RGBA(40, 20, 0, (int)(mem_t * 60)));
  }
  plat_clip_off();
  /* franjas negras (formato panoramico) */
  plat_rect(0, 0, SCR_W, VIEW_Y, RGBA(0, 0, 0, 255));
  plat_rect(0, VIEW_Y + VIEW_H, SCR_W, (float)(scr_h - VIEW_Y - VIEW_H), RGBA(4, 6, 10, 255));
}

/* ------------------------------------------------------------------ */
/* interfaz                                                            */
/* ------------------------------------------------------------------ */
static uint32_t who_color(int who) {
  switch (who) {
    case WHO_LUNA: return RGBA(143, 217, 201, 255);
    case WHO_TOMAS: return RGBA(242, 176, 122, 255);
    case WHO_NESTOR: return RGBA(229, 137, 124, 255);
    case WHO_CARTA: return RGBA(138, 90, 58, 255);
  }
  return RGBA(242, 166, 90, 255);
}
static const char *who_name(int who) {
  switch (who) { case WHO_LUNA: return "Luna"; case WHO_TOMAS: return "Tomás"; case WHO_NESTOR: return "Néstor"; case WHO_CARTA: return "Carta"; }
  return NULL;
}
static void draw_hint_bar(void) {
  float by = (float)(VIEW_Y + VIEW_H), bh = (float)(scr_h - VIEW_Y - VIEW_H);
  float y = by + bh - 24, x = 26;
  if (mode == M_EXPLORE) {
    icon(ICON_STICK_L, x, y - 3, 0.75f); icon(ICON_DPAD, x + 24, y - 6, 0.6f);
    text_draw(F_UI, x + 52, y + 13, "Caminar", NULL, RGBA(210, 205, 195, 255), -1); x += 52 + text_w(F_UI, "Caminar", NULL) + 22;
    icon(ICON_BTN_X, x, y - 2, 0.75f); text_draw(F_UI, x + 26, y + 13, "Interactuar", NULL, RGBA(210, 205, 195, 255), -1); x += 26 + text_w(F_UI, "Interactuar", NULL) + 22;
    icon(ICON_BTN_T, x, y - 2, 0.75f); text_draw(F_UI, x + 26, y + 13, "Cuaderno", NULL, RGBA(210, 205, 195, 255), -1); x += 26 + text_w(F_UI, "Cuaderno", NULL) + 22;
    icon(ICON_START, x, y + 1, 0.7f); text_draw(F_UI, x + 40, y + 13, "Pausa", NULL, RGBA(210, 205, 195, 255), -1);
  }
}
static void draw_dialog(void) {
  float by = (float)(VIEW_Y + VIEW_H);
  Line lines[6];
  int fi = (say_style == ST_MEMORY || say_style == ST_LETTER) ? F_HAND : F_UI;
  float lh = (float)(fonts[fi].line + 2), w = 560;
  int nl = wrap(fi, say_text, w, lines, 6);
  const char *name = who_name(say_who);
  float ph = 16 + (name ? 26 : 0) + nl * lh;
  float bar = (float)scr_h - by;
  float y0 = (float)scr_h - ph - 6; if (y0 > by + 2) y0 = by + 2 + (bar - 6 - ph) * 0.5f;
  uint32_t bg = say_style == ST_LETTER ? RGBA(234, 223, 200, 245) : RGBA(8, 10, 18, 228);
  panel(40, y0, SCR_W - 80, ph, bg);
  float y = y0 + 12;
  if (name) { text_draw(F_NAME, 56, y + fonts[F_NAME].ascent - 4, name, NULL, who_color(say_who), -1); y += 26; }
  uint32_t tc = say_style == ST_LETTER ? RGBA(58, 43, 30, 255) : (say_style == ST_THOUGHT ? RGBA(226, 218, 206, 255) : RGBA(246, 236, 222, 255));
  if (say_style == ST_MEMORY) tc = RGBA(255, 242, 218, 255);
  int left = (int)say_rev;
  for (int i = 0; i < nl && left > 0; i++) {
    int n = text_draw(fi, 56, y + fonts[fi].ascent, lines[i].s, lines[i].e, tc, left);
    left -= n; y += lh;
    /* los espacios que se cortaron en el salto de linea tambien cuentan */
    if (i + 1 < nl && lines[i].e < lines[i + 1].s) left -= (int)(lines[i + 1].s - lines[i].e);
  }
  if (say_rev >= say_total) {
    float bob = sinf(ui_t * 6) * 2;
    const short *r = ICON_RECT[ICON_MORE];
    plat_sprite(T(A_ICONS), r[0], r[1], r[2], r[3], SCR_W - 70, y0 + ph - 18 + bob, r[2] * 0.8f, r[3] * 0.8f, RGBA(255, 255, 255, 255), 0, 0, 1);
    icon(ICON_BTN_X, SCR_W - 100, y0 + ph - 24, 0.6f);
  }
}
static void draw_choices(void) {
  float lh = (float)(fonts[F_UI].line + 2);
  Line ls[4][3]; int nls[4]; float total = 0;
  for (int i = 0; i < ch_n; i++) { nls[i] = wrap(F_UI, ch_opts[i]->s, 470, ls[i], 3); total += nls[i] * lh + 12; }
  float bx = 80, bw = SCR_W - 160, bh = total + 18, by = (float)scr_h - bh - 10;
  panel(bx - 20, by - 8, bw + 40, bh + 16, RGBA(6, 8, 14, 220));
  float y = by + 6;
  static const int icon_for[4] = { ICON_BTN_T, ICON_BTN_O, ICON_BTN_S, ICON_DPAD };
  for (int i = 0; i < ch_n; i++) {
    float h = nls[i] * lh + 8;
    if (i == ch_sel) {
      plat_rect(bx - 12, y - 2, bw + 24, h + 2, RGBA(242, 166, 90, 70));
      plat_rect(bx - 12, y - 2, 3, h + 2, RGBA(242, 166, 90, 255));
    }
    icon(icon_for[i], bx - 2, y + (h - 22) / 2 - 1, 0.8f);
    for (int k = 0; k < nls[i]; k++)
      text_draw(F_UI, bx + 30, y + 4 + fonts[F_UI].ascent + k * lh, ls[i][k].s, ls[i][k].e, i == ch_sel ? RGBA(255, 248, 232, 255) : RGBA(222, 214, 202, 255), -1);
    y += h + 4;
  }
  { float tw = text_w(F_UI, "Elegir", NULL), tx = bx + bw + 12 - tw;
    icon(ICON_BTN_X, tx - 26, by - 30, 0.7f);
    text_shadow(F_UI, tx, by - 14, "Elegir", RGBA(230, 224, 214, 255)); }
  if (ch_timed) {
    float f = clampf(ch_left / (float)ch_timed, 0, 1);
    plat_rect(bx - 12, by - 14, bw + 24, 4, RGBA(255, 255, 255, 30));
    plat_rect(bx - 12, by - 14, (bw + 24) * f, 4, RGBA(242, 166, 90, 255));
  }
}
static void draw_toast(void) {
  if (toast_t <= 0 || !toast_txt) return;
  float a = clampf(toast_t / 0.5f, 0, 1) * 255;
  float w = text_w(F_HAND, toast_txt, NULL) + 40;
  float x = SCR_W - w - 24, y = VIEW_Y + 16;
  plat_rect(x, y, w, 30, RGBA(8, 10, 18, (int)(a * 0.8f)));
  plat_rect(x, y, 3, 30, RGBA(242, 166, 90, (int)a));
  text_draw(F_HAND, x + 18, y + 21, toast_txt, NULL, RGBA(255, 242, 216, (int)a), -1);
}
static void draw_banner(void) {
  if (mode != M_TRANS || trans_phase < 1) return;
  float a = trans_phase == 1 ? 0 : clampf(fminf(banner_t / 0.6f, (3.4f - banner_t) / 0.8f), 0, 1);
  if (trans_phase == 1) a = clampf(trans_t / 0.95f, 0, 1) * 0.0f;
  if (a <= 0.01f) return;
  char buf[32]; snprintf(buf, sizeof buf, "%s %s", T_ACT, art->act_num == 1 ? "I" : art->act_num == 2 ? "II" : art->act_num == 3 ? "III" : "IV");
  text_center(F_NAME, SCR_W / 2.0f, 150, buf, RGBA(242, 166, 90, (int)(a * 255)));
  text_center(F_TITLE, SCR_W / 2.0f, 215, art->act_name, RGBA(255, 240, 214, (int)(a * 255)));
}
static void draw_journal(void) {
  plat_rect(0, 0, SCR_W, (float)scr_h, RGBA(2, 3, 6, 170));
  float x = 90, y = 40, w = SCR_W - 180, h = (float)scr_h - 100;
  plat_rect(x, y, w, h, RGBA(234, 223, 200, 250));
  for (float ly = y + 70; ly < y + h - 8; ly += 28) plat_rect(x + 14, ly, w - 28, 1, RGBA(90, 70, 50, 40));
  uint32_t ink = RGBA(58, 43, 30, 255), red = RGBA(138, 74, 44, 255);
  text_draw(F_TITLE, x + 24, y + 56, T_JOURNAL, NULL, ink, -1);
  int idx[8], n = 0;
  for (int i = 0; i < 8; i++) if (notes_mask & (1u << i)) idx[n++] = i;
  if (n == 0) { text_draw(F_HAND, x + 30, y + 110, T_JOURNAL_EMPTY, NULL, ink, -1); }
  float cy = y + 92;
  for (int k = journal_page * 4; k < n && k < journal_page * 4 + 4; k++) {
    text_draw(F_NAME, x + 26, cy + 4, NOTE_TEXTS[idx[k]].title, NULL, red, -1); cy += 24;
    Line ls[3]; int nl = wrap(F_HAND, NOTE_TEXTS[idx[k]].body, w - 60, ls, 3);
    for (int i = 0; i < nl; i++) { text_draw(F_HAND, x + 30, cy + 4, ls[i].s, ls[i].e, ink, -1); cy += (float)(fonts[F_HAND].line); }
    cy += 8;
  }
  float fy = y + h + 14;
  icon(ICON_L1, 100, fy, 0.7f); icon(ICON_R1, 128, fy, 0.7f);
  char pg[32]; int pages = (n + 3) / 4; if (pages < 1) pages = 1; snprintf(pg, sizeof pg, "Página %d de %d", journal_page + 1, pages);
  text_draw(F_UI, 160, fy + 14, pg, NULL, RGBA(210, 205, 195, 255), -1);
  icon(ICON_BTN_T, SCR_W - 170, fy - 2, 0.75f); text_draw(F_UI, SCR_W - 142, fy + 14, "Cerrar", NULL, RGBA(210, 205, 195, 255), -1);
}
static void label_line(float x0, float y0, float x1, float y1) {
  uint32_t c = RGBA(242, 166, 90, 220);
  plat_rect(fminf(x0, x1), y0, fabsf(x1 - x0) < 1 ? 1 : fabsf(x1 - x0), 1, c);
  plat_rect(x1, fminf(y0, y1), 1, fabsf(y1 - y0) < 1 ? 1 : fabsf(y1 - y0), c);
  plat_rect(x1 - 1, y1 - 1, 3, 3, RGBA(255, 220, 160, 255));
}
/* etiqueta a la izquierda (alineada a la derecha, termina en x) o a la derecha (empieza en x) */
static void lab_r(float x, float y, const char *t) { text_shadow(F_UI, x, y + 5, t, RGBA(240, 232, 218, 255)); }
static void lab_l(float x, float y, const char *t) { text_shadow(F_UI, x - text_w(F_UI, t, NULL), y + 5, t, RGBA(240, 232, 218, 255)); }
static void draw_controls_diagram(float ox, float oy) {
  const float k = 0.62f;
  plat_sprite(T(A_CONTROLLER), 0, 0, 384, 192, ox, oy, 384 * k, 192 * k, RGBA(255, 255, 255, 255), 0, 0, 1);
#define PX(v) (ox + (v) * k)
#define PY(v) (oy + (v) * k)
  float rx = ox + 384 * k + 14, lx = ox - 14;
  /* hombros */
  lab_l(lx, PY(27), "Pág. anterior");             label_line(lx + 4, PY(27), PX(88), PY(27));
  lab_r(rx, PY(27), "Pág. siguiente");            label_line(rx - 4, PY(27), PX(296), PY(27));
  /* cruceta */
  lab_l(lx, PY(86), "Caminar / elegir");          label_line(lx + 4, PY(86), PX(106), PY(86));
  /* botones */
  float y1 = oy + 42, y2 = oy + 64, y3 = oy + 86, y4 = oy + 108;
  lab_r(rx, y1, "Cuaderno · opción 1");       label_line(rx - 4, y1, PX(280), PY(62));
  lab_r(rx, y2, "Seguir · opción 2");         label_line(rx - 4, y2, PX(304), PY(86));
  lab_r(rx, y3, "Interactuar · confirmar");   label_line(rx - 4, y3, PX(280), PY(110));
  lab_r(rx, y4, "Texto rápido · opción 3");   label_line(rx - 4, y4, PX(256), PY(86));
  /* sticks y START */
  lab_l(PX(150) + 30, PY(192) + 14, "Stick izq.: caminar");      label_line(PX(150), PY(192) + 8, PX(150), PY(126));
  lab_r(PX(234) - 30, PY(192) + 36, "Stick der.: mirar alrededor"); label_line(PX(234), PY(192) + 30, PX(234), PY(126));
  float sw = text_w(F_UI, "START: pausa", NULL);
  text_shadow(F_UI, PX(206) - sw / 2, PY(0) - 14, "START: pausa", RGBA(240, 232, 218, 255));
  label_line(PX(206), PY(0) - 8, PX(206), PY(87));
#undef PX
#undef PY
}
static void draw_controls_screen(void) {
  plat_rect(0, 0, SCR_W, (float)scr_h, RGBA(4, 6, 12, 235));
  text_center(F_TITLE, SCR_W / 2.0f, 70, T_CONTROLS, RGBA(255, 240, 214, 255));
  draw_controls_diagram(165, 140);
  icon(ICON_BTN_X, SCR_W / 2.0f - 50, (float)scr_h - 52, 0.8f);
  text_draw(F_UI, SCR_W / 2.0f - 20, (float)scr_h - 34, "Volver", NULL, RGBA(220, 214, 204, 255), -1);
}
static void menu_item(float y, const char *txt, int sel) {
  float w = text_w(F_NAME, txt, NULL);
  if (sel) { plat_rect(40, y - 22, w + 60, 32, RGBA(242, 166, 90, 60)); plat_rect(40, y - 22, 3, 32, RGBA(242, 166, 90, 255)); }
  text_shadow(F_NAME, 58, y, txt, sel ? RGBA(255, 244, 222, 255) : RGBA(190, 182, 170, 255));
}
static void draw_title(void) {
  plat_rect_gradx(0, 0, 420, (float)scr_h, RGBA(4, 6, 12, 215), RGBA(4, 6, 12, 0));
  text_shadow(F_TITLE, 40, 120, "Lago", RGBA(255, 240, 214, 255));
  text_shadow(F_TITLE, 70, 180, "Quieto", RGBA(255, 240, 214, 255));
  plat_rect(42, 192, 250, 3, RGBA(242, 166, 90, 220));
  Line ls[4]; int n = wrap(F_UI, T_TITLE_SUB1 " " T_TITLE_SUB2, 330, ls, 4);
  for (int i = 0; i < n; i++) text_draw(F_UI, 42, 220 + i * 22, ls[i].s, ls[i].e, RGBA(228, 218, 202, 255), -1);
  menu_item(344, T_START, menu_sel == 0);
  menu_item(382, T_CONTROLS, menu_sel == 1);
  int seen = 0; for (int i = 0; i < 5; i++) if (endings_seen_mask & (1 << i)) seen++;
  char buf[64]; snprintf(buf, sizeof buf, T_ENDINGS_SEEN, seen);
  text_draw(F_UI, 330, 344, buf, NULL, RGBA(160, 154, 144, 255), -1);
  icon(ICON_DPAD, 330, 372, 0.55f); text_draw(F_UI, 358, 388, "Elegir", NULL, RGBA(200, 195, 185, 255), -1);
  icon(ICON_BTN_X, 430, 368, 0.7f); text_draw(F_UI, 456, 388, "Aceptar", NULL, RGBA(200, 195, 185, 255), -1);
}
static void draw_pause(void) {
  plat_rect(0, 0, SCR_W, (float)scr_h, RGBA(3, 4, 8, 190));
  text_center(F_TITLE, SCR_W / 2.0f, 80, T_PAUSED, RGBA(255, 240, 214, 255));
  menu_item(140, T_RESUME, menu_sel == 0);
  menu_item(176, T_CONTROLS, menu_sel == 1);
  menu_item(212, T_TO_TITLE, menu_sel == 2);
}
static void draw_ending(void) {
  const EndingText *e = &ENDING_TEXTS[ending_idx];
  float a = clampf(ending_t / 1.6f, 0, 1);
  plat_rect(0, VIEW_Y, SCR_W, (float)(scr_h - VIEW_Y), RGBA(3, 4, 8, (int)(200 * a)));
  float y = 70;
  for (int i = 0; i < 4; i++) {
    float la = clampf((ending_t - i * 2.6f) / 1.6f, 0, 1);
    if (la <= 0) continue;
    Line ls[3]; int n = wrap(F_NAME, e->lines[i], 520, ls, 3);
    for (int k = 0; k < n; k++) {
      float w = text_w(F_NAME, "", NULL); (void)w;
      float lw = 0; { const char *s = ls[k].s; while (s < ls[k].e) { const Glyph *g = glyph_of(&fonts[F_NAME], utf8_next(&s)); if (g) lw += g->adv; } }
      text_draw(F_NAME, SCR_W / 2.0f - lw / 2, y + 20, ls[k].s, ls[k].e, RGBA(255, 240, 214, (int)(255 * la)), -1);
      y += 28;
    }
    y += 6;
  }
  float ka = clampf((ending_t - 4 * 2.6f) / 1.6f, 0, 1);
  if (ka > 0) {
    int seen = 0; for (int i = 0; i < 5; i++) if (endings_seen_mask & (1 << i)) seen++;
    char buf[48]; snprintf(buf, sizeof buf, "Final %d de 5 descubierto", seen);
    text_center(F_UI, SCR_W / 2.0f, y + 26, buf, RGBA(242, 166, 90, (int)(255 * ka)));
    text_center(F_TITLE, SCR_W / 2.0f, y + 86, e->name, RGBA(255, 240, 214, (int)(255 * ka)));
    if (ending_ready) {
      icon(ICON_BTN_X, SCR_W / 2.0f - 70, (float)scr_h - 50, 0.8f);
      text_draw(F_UI, SCR_W / 2.0f - 40, (float)scr_h - 32, T_TO_TITLE, NULL, RGBA(220, 214, 204, 255), -1);
    }
  }
}

void game_draw(void) {
  plat_rect(0, 0, SCR_W, (float)scr_h, RGBA(0, 0, 0, 255));
  draw_scene();
  switch (mode) {
    case M_TITLE: draw_title(); break;
    case M_CONTROLS: draw_controls_screen(); break;
    case M_EXPLORE: draw_hint_bar(); break;
    case M_TALK: draw_dialog(); break;
    case M_CHOICE: draw_choices(); break;
    case M_JOURNAL: draw_journal(); break;
    case M_PAUSE: draw_pause(); break;
    case M_ENDING: draw_ending(); break;
    default: break;
  }
  if (mode != M_ENDING && mode != M_TITLE && mode != M_CONTROLS) draw_toast();
  draw_banner();
  if (fade_a > 0.01f) plat_rect(0, 0, SCR_W, (float)scr_h, RGBA(0, 0, 0, (int)(fade_a * 255)));
}

/* ------------------------------------------------------------------ */
void game_init(void) {
  scr_h = plat_screen_h();
  fonts_setup();
  srand(12345);
  mode = M_TITLE; menu_sel = 0; fade_a = 1.0f;
  art = NULL; load_scene(0);
  act[A_TOMAS].mode = 1; clock_t_ = 0;
  trans_phase = 99;
  fade_a = 1.0f;
}
static float title_fade_in = 0;
int game_mode(void) { return mode; }
int game_choice_count(void) { return mode == M_CHOICE ? ch_n : 0; }
int game_scene(void) { return sc; }
int game_ending_shown(void) { return mode == M_ENDING ? ending_idx : -1; }
int game_ending_ready(void) { return mode == M_ENDING && ending_ready; }
int game_var(int v) { return var[v]; }
int game_exit_blocked(void) { return req_left() > 0; }

/* gancho del bot de pruebas: -1/1 = caminar hacia el proximo punto, 0 = ya estoy cerca (interactuar) */
int bot_target(void) {
  const Hot *best = NULL; float bd = 1e9f;
  for (int i = 0; i < nhots; i++) {
    const Hot *h = &hots[i];
    if (h->d->exit) continue;
    if (h->done) continue;
    float d = fabsf((float)hot_x(h) - act[A_LUNA].x);
    if (d < bd) { bd = d; best = h; }
  }
  if (!best) for (int i = 0; i < nhots; i++) if (hots[i].d->exit) best = &hots[i];
  if (!best) return 0;
  float dx = (float)hot_x(best) - act[A_LUNA].x;
  if (fabsf(dx) < 60) return 0;
  return dx > 0 ? 1 : -1;
}
