#!/usr/bin/env python3
"""
Exporta los graficos de la version web de "Lago Quieto" a texturas de PS2.

 - Abre tools/lago-quieto-web.html en Chromium (Playwright), llama a las mismas
   funciones de pintura que usa el juego web y guarda cada capa y cada cuadro de
   animacion de los personajes.
 - Convierte todo a texturas de 8 bits con paleta (PSMT8, el formato nativo de la
   PS2) y escribe assets/assets.bin + assets/assets_index.h.

Uso:  python3 tools/export_assets.py
Requiere: playwright (chromium), Pillow, numpy
"""
import base64, io, json, math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from playwright.sync_api import sync_playwright

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HTML = os.path.join(ROOT, 'tools', 'lago-quieto-web.html')
OUT = os.path.join(ROOT, 'assets')
os.makedirs(OUT, exist_ok=True)

CHUNK = 448          # columnas utiles por trozo
STORE_W = 512        # ancho real de cada textura de trozo (potencia de 2)
OVERLAP = 2
SCENES = ['s1', 's2', 's3', 's4']
# escala (texels por pixel web) de cada capa
LAYER_SCALE = {'sky': 0.25, 'far': 0.25, 'mid': 0.5, 'main': 0.5, 'fg': 0.25}

assets = []          # (name, blob, w, h)
blob = bytearray()


def pad_to(v, m):
    return (v + m - 1) // m * m


def swizzle_clut(entries):
    """entries: list de 256 (r,g,b,a) -> orden CSM1 de la GS (se intercambian 8..15 con 16..23)."""
    out = list(entries)
    for i in range(256):
        if (i & 0x18) == 8:
            out[i], out[i + 8] = out[i + 8], out[i]
    return out


def to_palette_image(img, colors=256):
    """RGBA/RGB -> (indices uint8 HxW, lista de 256 (r,g,b,a) con alpha 0..128)."""
    if img.mode == 'RGBA':
        a = np.array(img.getchannel('A'))
        has_alpha = (a < 250).any()
    else:
        has_alpha = False
    if has_alpha:
        q = img.quantize(colors=colors, method=Image.Quantize.FASTOCTREE)
        pal = q.getpalette('RGBA')
        pal = pal[:colors * 4]
        entries = [(pal[i * 4], pal[i * 4 + 1], pal[i * 4 + 2], pal[i * 4 + 3]) for i in range(len(pal) // 4)]
    else:
        rgb = img.convert('RGB')
        q = rgb.quantize(colors=colors, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
        pal = q.getpalette()[:colors * 3]
        entries = [(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2], 255) for i in range(len(pal) // 3)]
    while len(entries) < 256:
        entries.append((0, 0, 0, 0))
    ps2 = [(r, g, b, min(128, (a + 1) // 2)) for (r, g, b, a) in entries]
    return np.array(q), ps2


def add_texture(name, idx, clut, vis_w, vis_h):
    """idx: HxW uint8 (ya con el padding aplicado). Guarda CLUT(1024) + datos."""
    h, w = idx.shape
    assert w % 64 == 0 and h % 16 == 0, (name, w, h)
    sw = swizzle_clut(clut)
    cb = b''.join(struct.pack('4B', *e) for e in sw)
    off = len(blob)
    blob.extend(cb)
    blob.extend(idx.tobytes())
    while len(blob) % 128:
        blob.append(0)
    assets.append(dict(name=name, off=off, w=w, h=h, vw=vis_w, vh=vis_h))
    return len(assets) - 1


def pad_image_edge(arr, W, H):
    h, w = arr.shape[:2]
    out = np.zeros((H, W) + arr.shape[2:], dtype=arr.dtype)
    out[:h, :w] = arr
    if W > w:
        out[:h, w:] = arr[:, w - 1:w]
    if H > h:
        out[h:, :] = out[h - 1:h, :]
    return out


def png_from_dataurl(u):
    return Image.open(io.BytesIO(base64.b64decode(u.split(',', 1)[1]))).convert('RGBA')


def export_layer(scene, lname, img, p, info):
    """Escala, cuantiza una sola vez y corta en trozos con solapamiento."""
    s = LAYER_SCALE[lname]
    w = max(1, int(round(img.width * s)))
    h = max(1, int(round(img.height * s)))
    small = img.convert('RGBa').resize((w, h), Image.Resampling.LANCZOS).convert('RGBA')
    opaque = lname == 'sky' or (scene == 's2' and lname == 'main')
    if opaque:
        small = small.convert('RGB')
    idx, clut = to_palette_image(small)
    hp = pad_to(h, 16)
    idx = pad_image_edge(idx, w + STORE_W, hp)  # holgura a la derecha para el ultimo trozo
    n = (w + CHUNK - 1) // CHUNK
    first = len(assets)
    for i in range(n):
        x0 = i * CHUNK
        part = idx[:, x0:x0 + STORE_W]
        if part.shape[1] < STORE_W:
            part = pad_image_edge(part, STORE_W, hp)
        add_texture(f'{scene}_{lname}_{i}', np.ascontiguousarray(part), clut, min(CHUNK + OVERLAP, w - x0), h)
    info[lname] = dict(first=first, n=n, w=w, h=h, p=p, scale=s)


# ---------------------------------------------------------------- fuentes ---
def build_font(name, path, size, charset=range(32, 256), pad=2):
    font = ImageFont.truetype(path, size, layout_engine=ImageFont.Layout.BASIC)
    ascent, descent = font.getmetrics()
    line_h = ascent + descent
    W = 256
    x = y = pad
    row_h = 0
    glyphs = {}
    pending = []
    for cp in charset:
        ch = chr(cp)
        if 127 <= cp < 160:
            glyphs[cp] = (0, 0, 0, 0, 0, 0, 0)
            continue
        bbox = font.getbbox(ch, anchor='ls')
        gw = max(1, bbox[2] - bbox[0])
        gh = max(1, bbox[3] - bbox[1])
        adv = int(round(font.getlength(ch)))
        if x + gw + pad > W:
            x = pad
            y += row_h + pad
            row_h = 0
        pending.append((cp, ch, x, y, gw, gh, bbox[0], bbox[1], adv))
        x += gw + pad
        row_h = max(row_h, gh)
    H = pad_to(y + row_h + pad, 16)
    atlas = Image.new('L', (W, H), 0)
    d = ImageDraw.Draw(atlas)
    for cp, ch, gx, gy, gw, gh, bx, by, adv in pending:
        d.text((gx - bx, gy - by), ch, font=font, fill=255, anchor='ls')
        glyphs[cp] = (gx, gy, gw, gh, bx, by, adv)
    glyphs = dict(sorted(glyphs.items()))
    arr = np.array(atlas, dtype=np.uint8)
    clut = [(255, 255, 255, (i * 128 + 127) // 255) for i in range(256)]
    idx = add_texture(f'font_{name}', arr, clut, W, H)
    return idx, dict(line=line_h, ascent=ascent, glyphs=glyphs, size=size)


# --------------------------------------------------------- iconos y mando ---
def draw_icons():
    """Hoja de iconos 256x128: botones, L1/R1/L2/R2, stick, cruceta, start/select."""
    S = 4
    W, H = 256, 128
    im = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def circle(cx, cy, r, fill, outline=None, width=0):
        d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=fill, outline=outline, width=width * S)

    face = [(0, (120, 160, 255), 'x'), (1, (255, 110, 110), 'o'), (2, (255, 150, 220), 's'), (3, (110, 220, 150), 't')]
    for i, col, kind in face:
        cx, cy = 16 + i * 32, 16
        circle(cx, cy, 14, (20, 24, 40, 235), (200, 200, 210, 255), 1)
        k = 6
        lw = 3 * S
        if kind == 'x':
            d.line([(cx - k) * S, (cy - k) * S, (cx + k) * S, (cy + k) * S], fill=col, width=lw)
            d.line([(cx - k) * S, (cy + k) * S, (cx + k) * S, (cy - k) * S], fill=col, width=lw)
        elif kind == 'o':
            circle(cx, cy, 7, None, col, 3)
        elif kind == 's':
            d.rectangle([(cx - 6) * S, (cy - 6) * S, (cx + 6) * S, (cy + 6) * S], outline=col, width=lw)
        else:
            pts = [(cx, cy - 8), (cx + 8, cy + 6), (cx - 8, cy + 6)]
            d.polygon([(x * S, y * S) for x, y in pts], outline=col, width=lw)
    # hombros L1 R1 L2 R2 (y = 36..60)
    for i, label in enumerate(['L1', 'R1', 'L2', 'R2']):
        x0, y0 = 4 + i * 36, 34
        d.rounded_rectangle([x0 * S, y0 * S, (x0 + 32) * S, (y0 + 22) * S], radius=7 * S, fill=(20, 24, 40, 235), outline=(200, 200, 210, 255), width=S)
        f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 12 * S)
        d.text(((x0 + 16) * S, (y0 + 11) * S), label, font=f, fill=(235, 235, 240, 255), anchor='mm')
    # stick izquierdo y derecho (iconos) y cruceta
    for i, label in enumerate(['L', 'R']):
        cx, cy = 20 + i * 40, 86
        circle(cx, cy, 15, (20, 24, 40, 235), (200, 200, 210, 255), 1)
        circle(cx, cy, 9, (70, 76, 100, 255), (230, 230, 240, 255), 1)
        f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 9 * S)
        d.text((cx * S, cy * S), label, font=f, fill=(240, 240, 245, 255), anchor='mm')
    cx, cy = 116, 86
    for dx, dy, w_, h_ in [(-5, -15, 10, 30), (-15, -5, 30, 10)]:
        d.rounded_rectangle([(cx + dx) * S, (cy + dy) * S, (cx + dx + w_) * S, (cy + dy + h_) * S], radius=3 * S, fill=(20, 24, 40, 235), outline=(200, 200, 210, 255), width=S)
    d.rectangle([(cx - 4) * S, (cy - 4) * S, (cx + 4) * S, (cy + 4) * S], fill=(20, 24, 40, 255))
    # START / SELECT
    f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 8 * S)
    for i, label in enumerate(['START', 'SELECT']):
        x0, y0 = 144 + i * 56, 74
        d.rounded_rectangle([x0 * S, y0 * S, (x0 + 52) * S, (y0 + 20) * S], radius=10 * S, fill=(20, 24, 40, 235), outline=(200, 200, 210, 255), width=S)
        d.text(((x0 + 26) * S, (y0 + 10) * S), label, font=f, fill=(235, 235, 240, 255), anchor='mm')
    # flecha de "continuar" (triangulo) en 144,100
    d.polygon([(150 * S, 104 * S), (162 * S, 104 * S), (156 * S, 114 * S)], fill=(242, 166, 90, 255))
    return im.resize((W, H), Image.Resampling.LANCZOS)


ICONS = {  # nombre -> (x,y,w,h) dentro de la hoja
    'btn_x': (2, 2, 28, 28), 'btn_o': (34, 2, 28, 28), 'btn_s': (66, 2, 28, 28), 'btn_t': (98, 2, 28, 28),
    'l1': (4, 34, 32, 22), 'r1': (40, 34, 32, 22), 'l2': (76, 34, 32, 22), 'r2': (112, 34, 32, 22),
    'stick_l': (5, 71, 30, 30), 'stick_r': (45, 71, 30, 30), 'dpad': (96, 66, 40, 40),
    'start': (144, 74, 52, 20), 'select': (200, 74, 52, 20), 'more': (150, 104, 12, 10),
}


def draw_controller():
    """Diagrama del DualShock 2 (384x192). Las etiquetas las dibuja el juego."""
    S = 3
    W, H = 384, 192
    im = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    body = (38, 42, 58, 255)
    edge = (210, 214, 226, 255)

    def rr(x0, y0, x1, y1, r, fill, outline=None, w=0):
        d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=r * S, fill=fill, outline=outline, width=w * S)

    def circ(cx, cy, r, fill, outline=None, w=0):
        d.ellipse([(cx - r) * S, (cy - r) * S, (cx + r) * S, (cy + r) * S], fill=fill, outline=outline, width=w * S)

    # agarres
    circ(92, 140, 52, body, edge, 2)
    circ(292, 140, 52, body, edge, 2)
    rr(70, 44, 314, 150, 40, body, edge, 2)
    # hombros
    rr(56, 14, 120, 40, 10, (58, 64, 86, 255), edge, 2)
    rr(264, 14, 328, 40, 10, (58, 64, 86, 255), edge, 2)
    # cruceta
    cx, cy = 106, 86
    rr(cx - 8, cy - 26, cx + 8, cy + 26, 4, (20, 22, 32, 255), edge, 2)
    rr(cx - 26, cy - 8, cx + 26, cy + 8, 4, (20, 22, 32, 255), edge, 2)
    # botones de la derecha
    cx, cy = 280, 86
    syms = [(0, 24, 'x', (120, 160, 255)), (24, 0, 'o', (255, 110, 110)), (-24, 0, 's', (255, 150, 220)), (0, -24, 't', (110, 220, 150))]
    for dx, dy, k, col in syms:
        circ(cx + dx, cy + dy, 13, (20, 22, 32, 255), edge, 2)
        x_, y_ = cx + dx, cy + dy
        if k == 'x':
            d.line([(x_ - 5) * S, (y_ - 5) * S, (x_ + 5) * S, (y_ + 5) * S], fill=col, width=3 * S)
            d.line([(x_ - 5) * S, (y_ + 5) * S, (x_ + 5) * S, (y_ - 5) * S], fill=col, width=3 * S)
        elif k == 'o':
            circ(x_, y_, 6, None, col, 3)
        elif k == 's':
            d.rectangle([(x_ - 5) * S, (y_ - 5) * S, (x_ + 5) * S, (y_ + 5) * S], outline=col, width=3 * S)
        else:
            d.polygon([(x_ * S, (y_ - 7) * S), ((x_ + 7) * S, (y_ + 5) * S), ((x_ - 7) * S, (y_ + 5) * S)], outline=col, width=3 * S)
    # sticks
    for sx in (150, 234):
        circ(sx, 126, 24, (20, 22, 32, 255), edge, 2)
        circ(sx, 126, 15, (70, 76, 100, 255), (235, 235, 245, 255), 2)
    # start/select
    rr(166, 82, 190, 92, 5, (70, 76, 100, 255), edge, 1)
    rr(194, 82, 218, 92, 5, (70, 76, 100, 255), edge, 1)
    return im.resize((W, H), Image.Resampling.LANCZOS)


def glow_texture():
    n = 64
    yy, xx = np.mgrid[0:n, 0:n]
    r = np.sqrt((xx - n / 2 + 0.5) ** 2 + (yy - n / 2 + 0.5) ** 2) / (n / 2)
    a = np.clip(1 - r, 0, 1) ** 2.0
    idx = np.clip((a * 255).astype(np.uint8), 0, 255)
    clut = [(255, 255, 255, (i * 128 + 127) // 255) for i in range(256)]
    return idx, clut


# ------------------------------------------------------------------- main ---
def main():
    src = open(HTML, encoding='utf8').read()
    hook = ("window.__ex = { SC, loadScene, drawPerson, pcv, luna, tomas, nestor,"
            " layers: () => layers, sc: () => sc, MUS, setClock: v => { clock = v; } };\n")
    i = src.rindex('})();')
    src = src[:i] + hook + src[i:]
    src = src.replace('Math.sin(t * 2 + 1) * 3', 'Math.sin(t * 9.5 + 1) * 1.6')
    tmp = os.path.join(ROOT, 'tools', '_export_tmp.html')
    open(tmp, 'w', encoding='utf8').write(src)

    scene_info = {}
    char_sheets = {}
    with sync_playwright() as pw:
        br = pw.chromium.launch()
        page = br.new_page(viewport={'width': 1280, 'height': 720})
        errs = []
        page.on('pageerror', lambda e: errs.append(str(e)))
        page.goto('file://' + tmp)
        page.wait_for_timeout(800)
        for sid in SCENES:
            data = page.evaluate("""(sid) => {
                __ex.loadScene(sid);
                const L = __ex.layers(), sc = __ex.sc(), out = {};
                const u = c => c.toDataURL('image/png');
                if (L.sky) out.sky = u(L.sky);
                for (const k of ['far', 'mid', 'main', 'fg']) if (L[k]) out[k] = { d: u(L[k].c), p: L[k].p };
                out.hy = L.hy || 0; out.gy = sc.gy; out.w = sc.w; out.minX = sc.minX; out.maxX = sc.maxX;
                out.spawn = sc.spawn; out.dockEnd = sc.dockEnd || 0;
                out.sun = sc.sun; out.tint = sc.tint; out.shade = sc.shade; out.rays = !!sc.rays;
                out.lake = !!sc.lake; out.night = !!sc.night; out.interior = !!sc.interior; out.pollen = sc.pollen;
                out.act = sc.act; out.name = sc.name;
                return out;
            }""", sid)
            info = dict(hy=data['hy'], gy=data['gy'], w=data['w'], minX=data['minX'], maxX=data['maxX'], spawn=data['spawn'],
                        dockEnd=data['dockEnd'], sun=data['sun'], tint=data['tint'], rays=data['rays'], lake=data['lake'],
                        night=data['night'], interior=data['interior'], pollen=data['pollen'], act=data['act'], name=data['name'])
            if 'sky' in data:
                export_layer(sid, 'sky', png_from_dataurl(data['sky']), 0.0, info)
            for k in ['far', 'mid', 'main', 'fg']:
                if k in data:
                    export_layer(sid, k, png_from_dataurl(data[k]['d']), data[k]['p'], info)
            scene_info[sid] = info
            print('escena', sid, {k: (v['n'], v['w'], v['h']) for k, v in info.items() if isinstance(v, dict) and 'n' in v})

            kinds = ['luna', 'tomas'] + (['nestor'] if sid == 's4' else [])
            for kind in kinds:
                frames = []
                for k in range(9):
                    t = 0.0 if k == 0 else (k - 1) * (2 * math.pi / 9.5) / 8
                    walk = 0 if k == 0 else 1
                    u = page.evaluate("""([kind, t, walk]) => {
                        const p = { kind, x: 500, facing: 1, walk };
                        __ex.drawPerson(p, t); return __ex.pcv.toDataURL('image/png'); }""", [kind, t, walk])
                    im = png_from_dataurl(u).crop((94, 57, 286, 345))
                    im = im.convert('RGBa').resize((96, 144), Image.Resampling.LANCZOS).convert('RGBA')
                    frames.append(im)
                sheet = Image.new('RGBA', (320, 432), (0, 0, 0, 0))
                for k, im in enumerate(frames):
                    sheet.paste(im, ((k % 3) * 96, (k // 3) * 144))
                idx, clut = to_palette_image(sheet)
                a = add_texture(f'{sid}_{kind}', np.ascontiguousarray(idx), clut, 288, 432)
                char_sheets[(sid, kind)] = a
        br.close()
        if errs:
            print('ERRORES JS:', errs)
    os.remove(tmp)

    # fuentes
    fonts = {}
    inter = '/usr/share/fonts/opentype/inter/Inter-Regular.otf'
    if not os.path.exists(inter):
        inter = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    fonts['ui'] = build_font('ui', inter, 17)
    fonts['name'] = build_font('name', '/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf', 24)
    fonts['title'] = build_font('title', '/usr/share/fonts/truetype/liberation/LiberationSerif-Regular.ttf', 62, charset=range(32, 128))
    fonts['hand'] = build_font('hand', '/usr/share/fonts/truetype/liberation/LiberationSerif-Italic.ttf', 21)

    # iconos, mando, brillo
    icons = draw_icons()
    idx, clut = to_palette_image(icons)
    i_icons = add_texture('icons', np.ascontiguousarray(pad_image_edge(idx, 256, 128)), clut, 256, 128)
    ctrl = draw_controller()
    idx, clut = to_palette_image(ctrl)
    i_ctrl = add_texture('controller', np.ascontiguousarray(pad_image_edge(idx, 384, 192)), clut, 384, 192)
    gi, gc = glow_texture()
    i_glow = add_texture('glow', np.ascontiguousarray(gi), gc, 64, 64)

    with open(os.path.join(OUT, 'assets.bin'), 'wb') as f:
        f.write(bytes(blob))

    # ------------------------------------------------ cabecera para C ----
    L = []
    w = L.append
    w('/* Generado por tools/export_assets.py. No editar a mano. */')
    w('#ifndef ASSETS_INDEX_H\n#define ASSETS_INDEX_H\n')
    w('typedef struct { unsigned off; unsigned short w, h, vw, vh; } TexAsset;')
    w('typedef struct { int first, n, w, h; float p, scale; } LayerInfo;')
    w('typedef struct { float x, y, r; } Sun;')
    w('typedef struct {')
    w('  const char *id; int act_num; const char *act_name; int w, gy, min_x, max_x, spawn, dock_end; float hy;')
    w('  int lake, night, interior, rays; float sun_x, sun_y; unsigned tint_rgba;')
    w('  LayerInfo sky, far_, mid, main_, fg; int has_sky, has_far, has_mid, has_fg;')
    w('  int sheet_luna, sheet_tomas, sheet_nestor;')
    w('} SceneArt;\n')
    w('static const TexAsset ASSET_TABLE[%d] = {' % len(assets))
    for a in assets:
        w('  { %d, %d, %d, %d, %d }, /* %s */' % (a['off'], a['w'], a['h'], a['vw'], a['vh'], a['name']))
    w('};')
    w('#define ASSET_COUNT %d' % len(assets))
    w('#define A_ICONS %d\n#define A_CONTROLLER %d\n#define A_GLOW %d' % (i_icons, i_ctrl, i_glow))
    for k, (idx_, fm) in fonts.items():
        w('#define A_FONT_%s %d' % (k.upper(), idx_))
    w('\n/* iconos: x,y,w,h dentro de la hoja "icons" */')
    names = list(ICONS.keys())
    for n_ in names:
        w('#define ICON_%s %d' % (n_.upper(), names.index(n_)))
    w('static const short ICON_RECT[%d][4] = {' % len(names))
    for n_ in names:
        w('  { %d, %d, %d, %d }, /* %s */' % (*ICONS[n_], n_))
    w('};\n')

    def lay(li):
        return '{ %d, %d, %d, %d, %.4ff, %.4ff }' % (li['first'], li['n'], li['w'], li['h'], li['p'], li['scale'])
    zero = '{ 0, 0, 0, 0, 0.0f, 0.0f }'
    w('static const SceneArt SCENE_ART[%d] = {' % len(SCENES))
    for sid in SCENES:
        s = scene_info[sid]
        m = s['tint'] if isinstance(s['tint'], str) else 'rgba(0,0,0,0)'
        nums = [float(x) for x in m[m.index('(') + 1:m.index(')')].split(',')]
        tint = (int(nums[0]) & 255) | ((int(nums[1]) & 255) << 8) | ((int(nums[2]) & 255) << 16) | (int(round(nums[3] * 128)) << 24)
        act_num = int(['I', 'II', 'III', 'IV'].index(s['act'].split()[1]) + 1)
        sheets = [char_sheets.get((sid, k), -1) for k in ('luna', 'tomas', 'nestor')]
        w('  { "%s", %d, "%s", %d, %d, %d, %d, %d, %d, %.1ff, %d, %d, %d, %d, %.1ff, %.1ff, 0x%08xu,'
          % (sid, act_num, s['name'], s['w'], s['gy'], s['minX'], s['maxX'], s['spawn'], s['dockEnd'], s['hy'],
             int(s['lake']), int(s['night']), int(s['interior']), int(s['rays']), s['sun']['x'], s['sun']['y'], tint))
        w('    %s, %s, %s, %s, %s, %d, %d, %d, %d,' % (
            lay(s['sky']) if 'sky' in s else zero, lay(s['far']) if 'far' in s else zero,
            lay(s['mid']) if 'mid' in s else zero, lay(s['main']), lay(s['fg']) if 'fg' in s else zero,
            int('sky' in s), int('far' in s), int('mid' in s), int('fg' in s)))
        w('    %d, %d, %d },' % tuple(sheets))
    w('};\n')

    # fuentes
    w('typedef struct { short x, y, w, h, ox, oy, adv; } Glyph;')
    for k, (idx_, fm) in fonts.items():
        gl = fm['glyphs']
        first = min(gl)
        w('static const Glyph FONT_%s_GLYPHS[%d] = {' % (k.upper(), len(gl)))
        for cp in sorted(gl):
            gx, gy, gw, gh, bx, by, adv = gl[cp]
            w('  { %d, %d, %d, %d, %d, %d, %d },' % (gx, gy, gw, gh, bx, by, adv))
        w('};')
        w('#define FONT_%s_LINE %d\n#define FONT_%s_ASCENT %d\n#define FONT_%s_FIRST %d\n#define FONT_%s_COUNT %d'
          % (k.upper(), fm['line'], k.upper(), fm['ascent'], k.upper(), first, k.upper(), len(gl)))
    w('\n#endif')
    open(os.path.join(OUT, 'assets_index.h'), 'w').write('\n'.join(L) + '\n')
    print('assets:', len(assets), 'texturas,', len(blob) // 1024, 'KB')


if __name__ == '__main__':
    main()
