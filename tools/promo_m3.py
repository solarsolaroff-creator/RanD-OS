import os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

# RanD OS promo - Material Design 3 (Material You) style.
# Coordinates are in output pixels (480x300); everything is drawn at 2x.
# Usage: python3 tools/promo_m3.py <shots_dir> <out.gif>

SHOTS = sys.argv[1] if len(sys.argv) > 1 else 'shots/promo'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'promo_m3.gif'

S = 2
OW, OH = 480, 300
W, H = OW * S, OH * S
FRAME_MS = 60

# ---------- M3 baseline palette (light) ----------
PRIMARY = (103, 80, 164)
ON_PRIMARY = (255, 255, 255)
PRIMARY_CONT = (234, 221, 255)
ON_PRIMARY_CONT = (33, 0, 93)
SECONDARY = (98, 91, 113)
SECONDARY_CONT = (232, 222, 248)
ON_SECONDARY_CONT = (29, 25, 43)
TERTIARY = (125, 82, 96)
TERTIARY_CONT = (255, 216, 228)
ON_TERTIARY_CONT = (49, 17, 29)
SURFACE = (254, 247, 255)
SURF_LOWEST = (255, 255, 255)
SURF_LOW = (247, 242, 250)
SURF_CONT = (243, 237, 247)
SURF_HIGH = (236, 230, 240)
ON_SURFACE = (29, 27, 32)
ON_SURF_VAR = (73, 69, 79)
OUTLINE_VAR = (202, 196, 208)

FONTS = '/usr/share/fonts/roboto'
def F(weight, size_out):
    return ImageFont.truetype(os.path.join(FONTS, 'Roboto-%s.ttf' % weight), int(size_out * S))

def ease_out(t):      return 1 - (1 - t) ** 3
def ease_in_out(t):   return 3 * t * t - 2 * t * t * t
def back(t, k=1.1):   return 1 + (k + 1) * (t - 1) ** 3 + k * (t - 1) ** 2
def clip01(t):        return 0.0 if t < 0 else (1.0 if t > 1 else t)

_meas = ImageDraw.Draw(Image.new('RGBA', (8, 8)))
def width(text, f):
    return _meas.textlength(text, font=f)

def fit(text, weight, size_out, maxw_out):
    """Shrink the font until the text fits maxw_out."""
    s = size_out
    while s > 8 and width(text, F(weight, s)) > maxw_out * S:
        s -= 1
    return F(weight, s)

# ---------- background ----------
def make_bg(dx=0.0):
    """Tonal surface with three soft colour blobs (M3 tonal palette)."""
    im = Image.new('RGB', (W, H), SURFACE)
    l = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(l)
    for (cx, cy, r, col) in ((0.12 + dx, 0.08, 0.33, PRIMARY_CONT),
                             (0.95 + dx * 0.6, 0.18 + dx * 0.5, 0.29, TERTIARY_CONT),
                             (0.75 - dx * 0.5, 1.05 - dx * 0.4, 0.35, SECONDARY_CONT)):
        x, y, rr = cx * W, cy * H, r * W
        d.ellipse([x - rr, y - rr, x + rr, y + rr], fill=col + (140,))
    im = Image.alpha_composite(im.convert('RGBA'), l.filter(ImageFilter.GaussianBlur(64 * S)))
    return im.convert('RGB')

BGS_RAW = [make_bg(d) for d in (-0.05, 0.02, 0.07, -0.02)]


def build_palette():
    """Shared palette + dithered backgrounds (removes 96-colour banding)."""
    tw, th = OW // 4, OH // 4
    tiles = [b.resize((tw, th), Image.LANCZOS) for b in BGS_RAW]
    for name in ('installer.png', 'desktop.png', 'store.png', 'about.png'):
        try:
            tiles.append(Image.open(os.path.join(SHOTS, name)).convert('RGB')
                         .resize((tw, th), Image.LANCZOS))
        except Exception:
            pass
    strip = Image.new('RGB', (tw * len(tiles), th))
    for i, t in enumerate(tiles):
        strip.paste(t, (i * tw, 0))
    return strip.quantize(colors=96, method=Image.MEDIANCUT)


GPAL = build_palette()
BGS = [b.quantize(palette=GPAL, dither=Image.FLOYDSTEINBERG).convert('RGB')
       for b in BGS_RAW]

def shadow(size, radius, blur=12, alpha=40):
    w, h = size
    sh = Image.new('RGBA', (w + blur * 4, h + blur * 4), (0, 0, 0, 0))
    d = ImageDraw.Draw(sh)
    d.rounded_rectangle([blur * 2, blur * 2 + 2 * S, blur * 2 + w, blur * 2 + h],
                        radius=radius, fill=(24, 12, 40, alpha))
    return sh.filter(ImageFilter.GaussianBlur(blur))

def put(base, layer, cx, cy):
    base.alpha_composite(layer, (int(cx - layer.width / 2), int(cy - layer.height / 2)))

def pill(text, f, bg, fg, icon=None):
    tw = width(text, f)
    ih = f.size * 0.72
    h = int(ih + f.size * 0.62)
    w = int(tw + f.size * 1.5 + (ih + f.size * 0.5 if icon else 0))
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, w - 1, h - 1], radius=h // 2, fill=bg + (255,))
    x = f.size * 0.75
    if icon:
        r = ih / 2
        d.ellipse([x, h / 2 - r, x + 2 * r, h / 2 + r], fill=icon + (255,))
        x += 2 * r + f.size * 0.45
    d.text((x, h / 2 + f.size * 0.02), text, font=f, fill=fg + (255,), anchor='lm')
    return im

def squircle(size_px, radius_ratio=0.30):
    size_px = int(size_px)
    g = Image.new('RGB', (size_px, size_px))
    d = ImageDraw.Draw(g)
    for y in range(size_px):
        k = y / size_px
        d.line([(0, y), (size_px, y)],
               fill=tuple(int(PRIMARY[i] * (1 - k) + TERTIARY[i] * k) for i in range(3)))
    mask = Image.new('L', (size_px, size_px), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, size_px - 1, size_px - 1],
                                           radius=int(size_px * radius_ratio), fill=255)
    icon = Image.new('RGBA', (size_px, size_px), (0, 0, 0, 0))
    icon.paste(g, (0, 0), mask)
    ImageDraw.Draw(icon).text((size_px / 2, size_px / 2 - size_px * 0.03), 'R',
                              font=ImageFont.truetype(os.path.join(FONTS, 'Roboto-Bold.ttf'),
                                                      int(size_px * 0.54)),
                              fill=ON_PRIMARY + (255,), anchor='mm')
    sh = shadow((size_px, size_px), int(size_px * radius_ratio), blur=int(size_px * 0.09), alpha=55)
    out = Image.new('RGBA', sh.size, (0, 0, 0, 0))
    out.alpha_composite(sh, (0, 0))
    out.alpha_composite(icon, (sh.width // 2 - size_px // 2, sh.height // 2 - size_px // 2))
    return out

def shot_card(name, w_out=336, h_out=210, radius_out=21):
    w, h, radius = int(w_out * S), int(h_out * S), int(radius_out * S)
    img = Image.open(os.path.join(SHOTS, name)).convert('RGB')
    pad = int(6 * S)
    iw, ih = w - pad * 2, h - pad * 2
    img = img.resize((iw, ih), Image.LANCZOS)
    mask = Image.new('L', (iw, ih), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, iw - 1, ih - 1],
                                           radius=radius - pad, fill=255)
    layer = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle([0, 0, w - 1, h - 1], radius=radius,
                                            fill=SURF_LOWEST + (255,))
    layer.paste(img, (pad, pad), mask)
    sh = shadow((w, h), radius, blur=int(9 * S), alpha=52)
    out = Image.new('RGBA', sh.size, (0, 0, 0, 0))
    out.alpha_composite(sh, (0, 0))
    out.alpha_composite(layer, (sh.width // 2 - w // 2, sh.height // 2 - h // 2 - 3 * S))
    return out

# ---------------- scenes ----------------
def scene_intro(t, bg=BGS[0]):
    im = bg.copy().convert('RGBA')
    d = ImageDraw.Draw(im)

    a = clip01(t / 0.30)
    # soft expanding ring (M3 ripple feel)
    rp = clip01(t / 0.55)
    if rp > 0:
        rr = (34 + 44 * ease_out(rp)) * S
        ring = Image.new('RGBA', (W, H), (0, 0, 0, 0))
        ImageDraw.Draw(ring).ellipse([W / 2 - rr, 52 * S - rr, W / 2 + rr, 52 * S + rr],
                                     outline=PRIMARY + (int(90 * (1 - rp)),),
                                     width=int(2 * S))
        im.alpha_composite(ring)
    icon = squircle(66 * S)
    sc = 0.55 + 0.45 * back(a)
    icon = icon.resize((max(1, int(icon.width * sc)),) * 2, Image.LANCZOS)
    icon.putalpha(icon.getchannel('A').point(lambda v: int(v * min(1, a * 1.6))))
    put(im, icon, W / 2, (52 + 8 * (1 - a)) * S)

    l1 = clip01((t - 0.16) / 0.22)
    l2 = clip01((t - 0.32) / 0.24)
    if l1 > 0:
        dy = (1 - ease_out(l1)) * 16 * S
        d.text((W / 2, 124 * S + dy), 'Я сделал свою', font=F('Regular', 27),
               fill=ON_SURFACE + (int(255 * l1),), anchor='ma')
    if l2 > 0:
        dy = (1 - ease_out(l2)) * 18 * S
        f = fit('операционную систему', 'Bold', 31, 430)
        d.text((W / 2, 166 * S + dy), 'операционную систему', font=f,
               fill=PRIMARY + (int(255 * l2),), anchor='ma')
    ch = clip01((t - 0.55) / 0.30)
    if ch > 0:
        p = pill('с нуля · без Linux', F('Medium', 16), PRIMARY_CONT, ON_PRIMARY_CONT)
        p.putalpha(p.getchannel('A').point(lambda v: int(v * ch)))
        put(im, p, W / 2, (238 + 6 * (1 - ease_out(ch))) * S)
    return im.convert('RGB')


CHIPS = [('свой загрузчик', PRIMARY_CONT, ON_PRIMARY_CONT),
         ('без GRUB', SECONDARY_CONT, ON_SECONDARY_CONT),
         ('рабочий стол', TERTIARY_CONT, ON_TERTIARY_CONT),
         ('магазин .rapp', SECONDARY_CONT, ON_SECONDARY_CONT),
         ('сеть TCP/IP', PRIMARY_CONT, ON_PRIMARY_CONT),
         ('x86 · x86-64', TERTIARY_CONT, ON_TERTIARY_CONT)]


def scene_chips(t, bg=BGS[1]):
    im = bg.copy().convert('RGBA')
    d = ImageDraw.Draw(im)
    d.text((W / 2, 54 * S), 'Что внутри', font=F('Bold', 30), fill=ON_SURFACE, anchor='ma')
    d.text((W / 2, 92 * S), 'ядро, драйверы и интерфейс', font=F('Regular', 18),
           fill=ON_SURF_VAR, anchor='ma')

    f = F('Medium', 16)
    widths = [int(width(c[0], f) / S + 30) for c in CHIPS]
    gap = 10
    rows = [[0, 1], [2, 3], [4, 5]]
    y = 150
    for ri, row in enumerate(rows):
        total = sum(widths[i] for i in row) + gap * (len(row) - 1)
        x = OW / 2 - total / 2
        for ci, i in enumerate(row):
            p = clip01((t - 0.05 * (ri * 2 + ci)) / 0.30)
            if p > 0:
                ch = pill(CHIPS[i][0], f, CHIPS[i][1], CHIPS[i][2])
                sc = 0.8 + 0.2 * back(p)
                ch = ch.resize((max(1, int(ch.width * sc)), max(1, int(ch.height * sc))), Image.LANCZOS)
                ch.putalpha(ch.getchannel('A').point(lambda v: int(v * p)))
                put(im, ch, (x + widths[i] / 2) * S, (y - (1 - ease_out(p)) * 8) * S)
            x += widths[i] + gap
        y += 47
    return im.convert('RGB')


SCREENS = [('installer.png', 'свой загрузчик', 'установка или live-режим'),
           ('desktop.png', 'рабочий стол', 'окна, иконки, темы'),
           ('store.png', 'магазин приложений', 'свой формат .rapp'),
           ('about.png', 'x86 и x86-64', 'одно ядро, две сборки')]


def scene_screen(t, idx, bg=BGS[2]):
    name, cap, sub = SCREENS[idx]
    im = bg.copy().convert('RGBA')
    d = ImageDraw.Draw(im)

    p = ease_out(clip01(t / 0.32))
    sc = 0.90 + 0.10 * p
    card_img = shot_card(name)
    cw, chh = int(card_img.width * sc), int(card_img.height * sc)
    card_img = card_img.resize((cw, chh), Image.LANCZOS)
    card_img.putalpha(card_img.getchannel('A').point(lambda v: int(v * p)))
    drift = 3 * ease_in_out(clip01(t))
    put(im, card_img, W / 2, (114 + (1 - p) * 18 - drift) * S)

    a = clip01((t - 0.20) / 0.30)
    if a > 0:
        d.text((W / 2, (236 + (1 - a) * 8) * S), cap,
               font=F('Bold', 20), fill=ON_SURFACE + (int(255 * a),), anchor='ma')
        d.text((W / 2, (262 + (1 - a) * 8) * S), sub,
               font=F('Regular', 15), fill=ON_SURF_VAR + (int(255 * a),), anchor='ma')

    # carousel indicator (M3 style dots, active one wider)
    dot_y = 289
    n = len(SCREENS)
    total = n * 6 + (n - 1) * 5
    x = OW / 2 - total / 2
    for i in range(n):
        active = (i == idx)
        wver = 14 if active else 5
        col = PRIMARY if active else OUTLINE_VAR
        d.rounded_rectangle([x * S, (dot_y - 2) * S, (x + wver) * S, (dot_y + 2) * S],
                            radius=2 * S, fill=col + (255,))
        x += wver + 5
    return im.convert('RGB')


def scene_outro(t, bg=BGS[3]):
    im = bg.copy().convert('RGBA')
    d = ImageDraw.Draw(im)

    a = clip01(t / 0.30)
    d.text((W / 2, 74 * S), 'RanD OS 3.13', font=fit('RanD OS 3.13', 'Bold', 40, 380),
           fill=ON_SURFACE + (int(255 * a),), anchor='ma')
    d.text((W / 2, 124 * S), 'операционная система с нуля', font=fit('операционная система с нуля', 'Regular', 17, 400),
           fill=ON_SURF_VAR + (int(255 * a),), anchor='ma')

    b = clip01((t - 0.18) / 0.30)
    if b > 0:
        btn = pill('Скачать на GitHub', F('Medium', 17), PRIMARY, ON_PRIMARY)
        sc = 0.9 + 0.1 * back(b)
        btn = btn.resize((int(btn.width * sc), int(btn.height * sc)), Image.LANCZOS)
        btn.putalpha(btn.getchannel('A').point(lambda v: int(v * b)))
        put(im, btn, W / 2, (176 + 6 * (1 - ease_out(b))) * S)

    c = clip01((t - 0.36) / 0.32)
    if c > 0:
        labels = [('ISO', SECONDARY_CONT, ON_SECONDARY_CONT),
                  ('образ диска', TERTIARY_CONT, ON_TERTIARY_CONT),
                  ('x86 / x86-64', PRIMARY_CONT, ON_PRIMARY_CONT)]
        fs = F('Medium', 14)
        ws = [int(width(l[0], fs) / S + 26) for l in labels]
        total = sum(ws) + 18
        x = OW / 2 - total / 2
        for i, (text, bgc, fgc) in enumerate(labels):
            ch = pill(text, fs, bgc, fgc)
            ch.putalpha(ch.getchannel('A').point(lambda v: int(v * c)))
            put(im, ch, (x + ws[i] / 2) * S, (228 + 6 * (1 - ease_out(c))) * S)
            x += ws[i] + 9

    e = clip01((t - 0.55) / 0.35)
    if e > 0:
        d.text((W / 2, 272 * S), 'github.com/solarsolaroff-creator/RanD-OS',
               font=fit('github.com/solarsolaroff-creator/RanD-OS', 'Regular', 13, 430),
               fill=ON_SURF_VAR + (int(230 * e),), anchor='ma')
    return im.convert('RGB')


# ---------------- build ----------------
def scene_frames(fn, n):
    return [fn(k / (n - 1)) for k in range(n)]

blocks = [scene_frames(lambda t: scene_intro(t, BGS[0]), 34),
          scene_frames(lambda t: scene_chips(t, BGS[1]), 32)]
for i in range(len(SCREENS)):
    blocks.append(scene_frames(lambda t, i=i: scene_screen(t, i, BGS[2 + i % 2]), 28))
blocks.append(scene_frames(lambda t: scene_outro(t, BGS[3]), 40))

frames = []
for bi, block in enumerate(blocks):
    frames += block
    if bi + 1 < len(blocks):
        surf = Image.new('RGB', (W, H), SURFACE)
        for k in (1, 2):
            frames.append(Image.blend(block[-1], surf, k / 3))
        for k in (1, 2):
            frames.append(Image.blend(surf, blocks[bi + 1][0], k / 3))

print('frames:', len(frames), 'duration:', len(frames) * FRAME_MS / 1000, 's')
small = [f.resize((OW, OH), Image.LANCZOS) for f in frames]
pal = [f.quantize(palette=GPAL, dither=Image.NONE) for f in small]
pal[0].save(OUT, save_all=True, append_images=pal[1:], duration=FRAME_MS,
            loop=0, optimize=True, disposal=2)
print('promo m3:', OUT, len(pal), 'frames', os.path.getsize(OUT) // 1024, 'KiB')
