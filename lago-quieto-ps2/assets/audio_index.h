/* Generado por tools/make_audio.py. No editar a mano. */
#ifndef AUDIO_INDEX_H
#define AUDIO_INDEX_H
typedef struct { unsigned off; unsigned samples; int loop; } AudioClip;
enum {
  AU_MUS_S1 = 0,
  AU_MUS_S2 = 1,
  AU_MUS_S3 = 2,
  AU_MUS_S4 = 3,
  AU_MUS_GOOD = 4,
  AU_MUS_SAD = 5,
  AU_AMB_WIND = 6,
  AU_AMB_WATER = 7,
  AU_SFX_PICK = 8,
  AU_SFX_NOTE = 9,
  AU_SFX_RIPPLE = 10,
  AU_SFX_ENGINE = 11,
  AU_SFX_LANTERN = 12,
  AU_SFX_STEP_GRASS = 13,
  AU_SFX_STEP_WOOD = 14,
  AU_SFX_CLICK = 15,
  AU__COUNT
};
static const AudioClip AUDIO_TABLE[16] = {
  { 0, 409248, 1 }, /* mus_s1 */
  { 818496, 409248, 1 }, /* mus_s2 */
  { 1636992, 409248, 1 }, /* mus_s3 */
  { 2455488, 409248, 1 }, /* mus_s4 */
  { 3273984, 409248, 1 }, /* mus_good */
  { 4092480, 635040, 1 }, /* mus_sad */
  { 5362560, 126788, 1 }, /* amb_wind */
  { 5616144, 126788, 1 }, /* amb_water */
  { 5869728, 2646, 0 }, /* sfx_pick */
  { 5875024, 13009, 0 }, /* sfx_note */
  { 5901056, 35280, 0 }, /* sfx_ripple */
  { 5971616, 88200, 0 }, /* sfx_engine */
  { 6148016, 37926, 0 }, /* sfx_lantern */
  { 6223872, 3087, 0 }, /* sfx_step_grass */
  { 6230048, 3087, 0 }, /* sfx_step_wood */
  { 6236224, 882, 0 }, /* sfx_click */
};
#define AUDIO_RATE 22050
#endif
