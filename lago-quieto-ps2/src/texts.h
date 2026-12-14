#ifndef TEXTS_H
#define TEXTS_H
/* Textos fijos del juego (los del guion estan en story/story.txt) */
typedef struct { const char *title, *body; } NoteText;
typedef struct { const char *name; const char *lines[4]; int sad; } EndingText;

extern const NoteText NOTE_TEXTS[8];
extern const EndingText ENDING_TEXTS[5];

/* UI */
#define T_START        "Empezar"
#define T_CONTROLS     "Controles"
#define T_TITLE_SUB1   "Dos hermanos vuelven a la cabaña donde todo se rompió."
#define T_TITLE_SUB2   "Lo que digan, lo que callen y lo que hagan esta noche cambia cómo termina."
#define T_ENDINGS_SEEN "Finales descubiertos: %d de 5"
#define T_PAUSED       "En pausa"
#define T_RESUME       "Continuar"
#define T_TO_TITLE     "Volver al título"
#define T_JOURNAL      "Cuaderno de Luna"
#define T_JOURNAL_EMPTY "Todavía no escribí nada. Voy a anotar lo que encuentre."
#define T_NEW_PAGE     "Nueva página en el cuaderno"
#define T_ACT          "Acto"
#define T_PLAY_AGAIN   "Jugar de nuevo"
#endif
