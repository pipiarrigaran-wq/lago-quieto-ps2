#!/usr/bin/env python3
"""Reconstruye una escena a 640x360 desde assets.bin (misma matematica que el motor en C)."""
import re, struct, sys, numpy as np
from PIL import Image
root = __file__.rsplit('/tools/', 1)[0]
blob = open(root + '/assets/assets.bin', 'rb').read()
hdr = open(root + '/assets/assets_index.h').read()
tbl = [tuple(map(int, m)) + (n,) for *m, n in [(*re.match(r'\s*\{ (\d+), (\d+), (\d+), (\d+), (\d+) \}, /\* (\S+) \*/', l).groups()[:5], re.match(r'\s*\{ (\d+), (\d+), (\d+), (\d+), (\d+) \}, /\* (\S+) \*/', l).group(6)) for l in hdr.splitlines() if re.match(r'\s*\{ \d+, \d+, \d+, \d+, \d+ \}, /\* \S+ \*/', l)]]
names = {t[5]: t for t in tbl}

def unswz(i):
    # orden CSM1 -> indice logico (la permutacion es su propia inversa)
    return i ^ 0x18 if (i & 0x18) in (8, 0x10) else i

def tex(name):
    off, w, h, vw, vh, _ = names[name]
    clut = np.frombuffer(blob[off:off+1024], dtype=np.uint8).reshape(256, 4)
    pal = np.zeros((256, 4), np.uint8)
    for i in range(256):
        pal[i] = clut[i ^ 0x18] if (i & 0x18) in (8, 0x10) else clut[i]
    data = np.frombuffer(blob[off+1024:off+1024+w*h], dtype=np.uint8).reshape(h, w)
    rgba = pal[data].astype(np.float32)
    rgba[..., 3] = np.minimum(255, rgba[..., 3] * 255 / 128)
    return Image.fromarray(rgba.astype(np.uint8), 'RGBA'), vw, vh

def layer(scene, ln, scale_to_ps2):
    chunks = sorted(k for k in names if k.startswith(f'{scene}_{ln}_'))
    if not chunks: return None
    parts = []
    for i, k in enumerate(chunks):
        im, vw, vh = tex(k)
        vw2 = 448 if i < len(chunks) - 1 else vw
        parts.append(im.crop((0, 0, vw2, vh)))
    W = sum(p.width for p in parts); H = parts[0].height
    full = Image.new('RGBA', (W, H)); x = 0
    for p in parts: full.paste(p, (x, 0)); x += p.width
    return full.resize((int(full.width * scale_to_ps2), int(full.height * scale_to_ps2)), Image.Resampling.BILINEAR)

def char(scene, kind, frame):
    im, _, _ = tex(f'{scene}_{kind}')
    return im.crop(((frame % 3) * 96, (frame // 3) * 144, (frame % 3) * 96 + 96, (frame // 3) * 144 + 144))

scene = sys.argv[1] if len(sys.argv) > 1 else 's1'
cam = float(sys.argv[2]) if len(sys.argv) > 2 else 0
out = Image.new('RGBA', (640, 360), (0, 0, 0, 255))
par = {'s1': dict(far=.12, mid=.35, main=1, fg=1.35), 's2': dict(main=1, fg=1.3), 's3': dict(far=.1, mid=.25, main=1, fg=1.25), 's4': dict(far=.1, mid=.25, main=1, fg=1.25)}[scene]
sk = layer(scene, 'sky', 2.0)
if sk: out.alpha_composite(sk.crop((0, 0, 640, 360)))
for ln, sc_ in [('far', 2.0), ('mid', 1.0), ('main', 1.0), ('fg', 2.0)]:
    if ln not in par: continue
    L = layer(scene, ln, sc_)
    if L is None: continue
    ox = int(-cam * par[ln] * 0.5)
    out.alpha_composite(L, dest=(max(0, ox), 0), source=(max(0, -ox), 0)) if ox <= 0 else None
gy = {'s1': 620, 's2': 640, 's3': 612, 's4': 612}[scene] * 0.5
for kind, px in [('luna', 300), ('tomas', 230)]:
    c = char(scene, kind, 0)
    out.alpha_composite(c, dest=(int(px - 48 - cam * 0.5), int(gy - 140)))
out.convert('RGB').save(f'/tmp/claude-0/-home-claude/c12c6d25-ddf5-5518-a019-2e915249f25d/scratchpad/prev_{scene}.png')
print('ok', scene)
