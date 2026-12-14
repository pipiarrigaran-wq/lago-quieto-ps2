#ifndef SCRIPT_H
#define SCRIPT_H
/* Formato del guion compilado (ver tools/gen_script.py) */
enum { OP_END, OP_SAY, OP_CHOICE, OP_OPT, OP_SET, OP_IF, OP_JMP, OP_NOTE, OP_CALL, OP_WALK, OP_WAIT };
enum { V_TRUST, V_PUSHED, V_LIE, V_READ, V_CONFESSED, V_STOPPED, V_LETTER, V_DADVIEW, V_DADMEET, V_EXPOSED, V__COUNT };
enum { WHO_NONE, WHO_LUNA, WHO_TOMAS, WHO_NESTOR, WHO_CARTA };
enum { ST_NORMAL, ST_THOUGHT, ST_MEMORY, ST_LETTER };

typedef struct { unsigned char op, x; short a, b, c; const char *s, *s2, *s3; } Op;
typedef struct { int scene; short x, y; const char *label; unsigned char req, exit, dyn; int start; } HotDef;

#include "script_data.h"
extern const Op SCRIPT_OPS[];
extern const int SCRIPT_OP_COUNT;
extern const int INTRO_START[4];
extern const HotDef HOT_DEFS[];
extern const int HOT_COUNT;
#endif
