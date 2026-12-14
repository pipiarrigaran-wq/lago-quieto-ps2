#!/usr/bin/env python3
"""Compila story/story.txt a src/script_data.c y src/script_data.h (bytecode para el motor)."""
import os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'story', 'story.txt')

WHO = {'none': 0, 'luna': 1, 'tomas': 2, 'nestor': 3, 'carta': 4}
VARS = {'trust': 'V_TRUST', 'pushed': 'V_PUSHED', 'lie': 'V_LIE', 'read': 'V_READ', 'confessed': 'V_CONFESSED',
        'stopped': 'V_STOPPED', 'letter': 'V_LETTER', 'dadview': 'V_DADVIEW', 'dadmeet': 'V_DADMEET', 'exposed': 'V_EXPOSED'}
SCENES = {'s1': 0, 's2': 1, 's3': 2, 's4': 3}
NOTES = ['n1', 'n2', 'n3', 'n4', 'n5', 'n6', 'n7', 'n8']
ACTORS = {'luna': 0, 'tomas': 1, 'nestor': 2}


def clean(t):
    t = t.replace('…', '...').replace('—', '-').replace('–', '-').replace('“', '"').replace('”', '"')
    for ch in t:
        if ord(ch) > 255:
            raise SystemExit(f'caracter fuera de Latin-1 en: {t!r} ({ch!r})')
    return t


def cstr(t):
    if t is None:
        return 'NULL'
    t = clean(t)
    out = ''
    for ch in t:
        if ch == '"':
            out += '\\"'
        elif ch == '\\':
            out += '\\\\'
        elif ord(ch) < 128:
            out += ch
        else:
            out += ''.join('\\%03o' % b for b in ch.encode('utf-8'))
    return '"' + out + '"'


class Label:
    pass


ops = []        # dicts o Label
calls = set()
conds = set()


def emit(**kw):
    kw.setdefault('x', 0); kw.setdefault('a', 0); kw.setdefault('b', 0); kw.setdefault('c', 0)
    kw.setdefault('s', None); kw.setdefault('s2', None); kw.setdefault('s3', None)
    ops.append(kw)
    return kw


def tokens(line):
    """devuelve (comando, [strings entre comillas], {clave: valor}, [palabras])"""
    m = re.match(r'(\S+)\s*(.*)$', line)
    cmd, rest = m.group(1), m.group(2)
    attrs = {}
    for k, v in re.findall(r'(\w+)=("[^"]*"|\S+)', rest):
        attrs[k] = v[1:-1] if v.startswith('"') else v
    strs = re.findall(r'"([^"]*)"', re.sub(r'\w+="[^"]*"', '', rest))
    words = re.sub(r'"[^"]*"', '', re.sub(r'\w+="[^"]*"', '', rest)).split()
    return cmd, strs, attrs, words


def find_endif(lines, i, end):
    depth = 0
    for j in range(i, end):
        c = tokens(lines[j])[0]
        if c == 'if':
            depth += 1
        elif c == 'endif':
            depth -= 1
            if depth == 0:
                return j
    raise SystemExit('falta endif para: ' + lines[i])


def compile_range(lines, i, end):
    while i < end:
        cmd, strs, attrs, words = tokens(lines[i])
        if cmd == 'if':
            ef = find_endif(lines, i, end)
            compile_if(lines, i, ef)
            i = ef + 1
        elif cmd == 'choice':
            i = compile_choice(lines, i, end)
        else:
            compile_simple(lines[i])
            i += 1


def compile_simple(line):
    cmd, strs, attrs, words = tokens(line)
    if cmd in ('say', 'th', 'mem', 'letter'):
        if cmd == 'say':
            who, style = WHO[words[0]], 0
        elif cmd == 'th':
            who, style = WHO['luna'], 1
        elif cmd == 'mem':
            who, style = 0, 2
        else:
            who, style = WHO['carta'], 3
        emit(op='OP_SAY', a=who, x=style, s=strs[0])
    elif cmd == 'note':
        emit(op='OP_NOTE', a=NOTES.index(words[0]))
    elif cmd == 'set':
        for k, v in re.findall(r'(\w+)=(\S+)', line):
            add = v.startswith('+')
            emit(op='OP_SET', s=VARS[k], b=1 if add else 0, c=int(v))
    elif cmd == 'call':
        name = words[0]
        calls.add(name)
        args = [int(w) for w in words[1:]]
        emit(op='OP_CALL', s=name, b=args[0] if args else 0, c=args[1] if len(args) > 1 else 0)
    elif cmd == 'walk':
        emit(op='OP_WALK', a=ACTORS[words[0]], b=int(words[1]), c=int(words[2]))
    elif cmd == 'wait':
        emit(op='OP_WAIT', a=int(words[0]))
    else:
        raise SystemExit('comando desconocido: ' + line)


def compile_if(lines, i, endif):
    """lines[i] es 'if X' o 'elif X'; endif es el indice del endif comun."""
    cond = tokens(lines[i])[3][0]
    conds.add(cond)
    ifop = emit(op='OP_IF', s=cond)
    depth = 0
    p = None
    for j in range(i + 1, endif):
        c = tokens(lines[j])[0]
        if c == 'if':
            depth += 1
        elif c == 'endif':
            depth -= 1
        elif depth == 0 and c in ('else', 'elif'):
            p = j
            break
    then_end = p if p is not None else endif
    compile_range(lines, i + 1, then_end)
    else_l, end_l = Label(), Label()
    ifop['target'] = else_l
    if p is None:
        ops.append(else_l)
        return
    jmp = emit(op='OP_JMP'); jmp['target'] = end_l
    ops.append(else_l)
    if tokens(lines[p])[0] == 'elif':
        compile_if(lines, p, endif)
    else:
        compile_range(lines, p + 1, endif)
    ops.append(end_l)


def compile_choice(lines, i, end):
    attrs = tokens(lines[i])[2]
    depth = 0
    pos, j = [], i
    while True:
        j += 1
        c = tokens(lines[j])[0]
        if c == 'choice':
            depth += 1
        elif c == 'endchoice':
            if depth == 0:
                break
            depth -= 1
        elif c == 'opt' and depth == 0:
            pos.append(j)
    ch = emit(op='OP_CHOICE', a=len(pos), b=int(attrs.get('timed', 0)), c=int(attrs.get('def', 0)))
    opts = []
    for jj in pos:
        _, strs, at, _ = tokens(lines[jj])
        opts.append(emit(op='OP_OPT', s=strs[0], s2=at.get('log'), s3=at.get('big'), a=int(at.get('trust', 0))))
    end_l = Label()
    for n, jj in enumerate(pos):
        lab = Label()
        ops.append(lab)
        opts[n]['target'] = lab
        compile_range(lines, jj + 1, pos[n + 1] if n + 1 < len(pos) else j)
        jmp = emit(op='OP_JMP'); jmp['target'] = end_l
    ops.append(end_l)
    return j + 1


def main():
    raw = [l.rstrip('\n') for l in open(SRC, encoding='utf8')]
    lines = []
    for l in raw:
        s = l.strip()
        if not s or s.startswith('#'):
            continue
        lines.append(s)
    intros = {}
    hots = []
    i = 0
    while i < len(lines):
        cmd, strs, attrs, words = tokens(lines[i])
        if cmd == 'intro':
            sid = words[0]
            start = Label()
            ops.append(start)
            i += 1
            j = i
            while lines[j] != 'end':
                j += 1
            compile_range(lines, i, j)
            emit(op='OP_END')
            intros[sid] = start
            i = j + 1
        elif cmd == 'hot':
            sid, hid = words[0], words[1]
            start = Label()
            ops.append(start)
            i += 1
            j = i
            while lines[j] != 'end':
                j += 1
            compile_range(lines, i, j)
            emit(op='OP_END')
            hots.append(dict(scene=SCENES[sid], id=hid, x=int(attrs['x']), y=int(attrs['y']), label=attrs['label'],
                             req='req' in words, exit='exit' in words, dyn='dyn' in words, start=start))
            i = j + 1
        else:
            raise SystemExit('linea inesperada: ' + lines[i])

    # asignar indices
    idx = 0
    for o in ops:
        if isinstance(o, Label):
            o.index = idx
        else:
            o['index'] = idx
            idx += 1
    # texto de salida
    cs = []
    w = cs.append
    w('/* Generado por tools/gen_script.py. No editar a mano. */')
    w('#include "script.h"\n')
    w('const Op SCRIPT_OPS[%d] = {' % idx)
    for o in ops:
        if isinstance(o, Label):
            continue
        a, b, c = o['a'], o['b'], o['c']
        if 'target' in o:
            b = o['target'].index
        s = o['s']
        if o['op'] == 'OP_SET':
            w('  { OP_SET, 0, %s, %d, %d, NULL, NULL, NULL },' % (o['s'], b, c))
            continue
        if o['op'] == 'OP_IF':
            w('  { OP_IF, 0, COND_%s, %d, 0, NULL, NULL, NULL },' % (s, b))
            continue
        if o['op'] == 'OP_CALL':
            w('  { OP_CALL, 0, CALL_%s, %d, %d, NULL, NULL, NULL },' % (s, b, c))
            continue
        w('  { %s, %d, %d, %d, %d, %s, %s, %s },' % (o['op'], o['x'], a, b, c, cstr(o['s']), cstr(o['s2']), cstr(o['s3'])))
    w('};')
    w('const int SCRIPT_OP_COUNT = %d;' % idx)
    w('\nconst int INTRO_START[4] = { %s };' % ', '.join(str(intros[s].index) if s in intros else '-1' for s in ['s1', 's2', 's3', 's4']))
    w('\nconst HotDef HOT_DEFS[%d] = {' % len(hots))
    for h in hots:
        w('  { %d, %d, %d, %s, %d, %d, %d, %d },' % (h['scene'], h['x'], h['y'], cstr(h['label']), int(h['req']), int(h['exit']), int(h['dyn']), h['start'].index))
    w('};')
    w('const int HOT_COUNT = %d;' % len(hots))
    open(os.path.join(ROOT, 'src', 'script_data.c'), 'w', encoding='utf8').write('\n'.join(cs) + '\n')

    hs = ['/* Generado por tools/gen_script.py. No editar a mano. */', '#ifndef SCRIPT_DATA_H', '#define SCRIPT_DATA_H', '']
    hs.append('enum {')
    for n, c in enumerate(sorted(calls)):
        hs.append('  CALL_%s = %d,' % (c, n))
    hs.append('  CALL__COUNT')
    hs.append('};')
    hs.append('enum {')
    for n, c in enumerate(sorted(conds)):
        hs.append('  COND_%s = %d,' % (c, n))
    hs.append('  COND__COUNT')
    hs.append('};')
    hs.append('#endif')
    open(os.path.join(ROOT, 'src', 'script_data.h'), 'w').write('\n'.join(hs) + '\n')
    print('ops:', idx, 'hotspots:', len(hots), 'calls:', sorted(calls), 'conds:', sorted(conds))


if __name__ == '__main__':
    main()
