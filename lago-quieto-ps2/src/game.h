#ifndef GAME_H
#define GAME_H
#include "platform.h"

enum {
  M_TITLE, M_CONTROLS, M_EXPLORE, M_TALK, M_CHOICE, M_JOURNAL, M_TRANS, M_PAUSE, M_ENDING, M_BUSY
};

void game_init(void);
void game_update(float dt, const PadState *pad);
void game_draw(void);

/* ganchos para las pruebas automaticas */
int  game_mode(void);
int  game_choice_count(void);
int  game_scene(void);
int  game_ending_shown(void);   /* -1 si todavia no hay final; si no, indice 0..4 */
int  game_ending_ready(void);   /* 1 cuando ya se mostro todo el texto del final */
int  game_var(int v);
int  game_exit_blocked(void);
#endif
