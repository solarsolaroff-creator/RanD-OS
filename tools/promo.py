import os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter

# RanD OS promo animation builder.
# Usage: python3 tools/promo.py <shots_dir> <out.gif>
# Screens in shots_dir: boot1.png boot2.png installer.png desktop.png store.png about.png

SHOTS = sys.argv[1] if len(sys.argv) > 1 else 'shots/promo'
OUT = sys.argv[2] if len(sys.argv) > 2 else 'promo.gif'

W, H = 480, 300
BG = (8, 11, 16)
GREEN = (120, 255, 140)
BLUE = (90, 200, 255)
GREY = (150, 160, 175)
WHITE = (240, 245, 250)

FDIR = '/usr/share/fonts/dejavu'
def font(name, size):
    return ImageFont.truetype(os.path.join(FDIR, name), size)

F_TITLE = font('DejaVuSans-Bold.ttf', 32)
F_SUB = font('DejaVuSans.ttf', 19)
F_SMALL = font('DejaVuSans.ttf', 15)
F_TINY = font('DejaVuSansMono.ttf', 13)


def load(name):
    im = Image.open(os.path.join(SHOTS, name)).convert('RGB')
    return im.resize((W, H), Image.NEAREST)


def center_text(d, y, text, f, fill):
    x = (W - d.textlength(text, font=f)) / 2
    d.text((x, y), text, font=f, fill=fill)


def card(lines, dots=3):
    """Static intro/outro card. lines = [(text, font, fill, y)]."""
    im = Image.new('RGB', (W, H), BG)
    d = ImageDraw.Draw(im)
    d.rectangle([0, H - 4, W, H], fill=GREEN)
    for text, f, fill, y in lines:
        center_text(d, y, text, f, fill)
    # small blinking cursor under the last line
    if dots:
        y = H - 46
        for i in range(dots):
            d.rectangle([W // 2 - 18 + i * 14, y, W // 2 - 8 + i * 14, y + 8], fill=GREEN)
    return im


def typewriter(text, f, y, fill, done_prev=()):
    """Frames revealing text char by char over the intro card."""
    frames = []
    for n in range(0, len(text) + 1, 2):
        im = card(done_prev, dots=0)
        d = ImageDraw.Draw(im)
        shown = text[:n]
        x = (W - d.textlength(text, font=f)) / 2
        d.text((x, y), shown, font=f, fill=fill)
        if n < len(text):
            cx = x + d.textlength(shown, font=f) + 2
            d.rectangle([cx, y + 2, cx + 9, y + 27], fill=fill)
        frames.append(im)
    return frames


def caption(im, text, sub=None):
    im = im.copy()
    d = ImageDraw.Draw(im)
    d.rectangle([0, H - 54, W, H], fill=(4, 6, 10))
    d.rectangle([0, H - 54, W, H - 52], fill=GREEN)
    d.text((14, H - 42), text, font=F_SUB, fill=WHITE)
    if sub:
        d.text((14, H - 22), sub, font=F_TINY, fill=GREY)
    return im


def ken_burns(im, frames, zoom_from=1.0, zoom_to=1.08):
    """Smooth zoom of a screenshot."""
    out = []
    for i in range(frames):
        z = zoom_from + (zoom_to - zoom_from) * i / max(1, frames - 1)
        w, h = int(W / z), int(H / z)
        x = (W - w) // 2
        y = (H - h) // 2
        out.append(im.crop((x, y, x + w, y + h)).resize((W, H), Image.BILINEAR))
    return out


def fade(a, b, steps=5):
    out = []
    for i in range(1, steps):
        out.append(Image.blend(a, b, i / steps))
    return out


frames = []

# ---- 1. intro ----
intro = card([('Я сделал', F_TITLE, WHITE, 92)], dots=0)
frames += [intro] * 6
frames += typewriter('свою', F_TITLE, 132, GREEN, (('Я сделал', F_TITLE, WHITE, 92),))
hold = card([('Я сделал', F_TITLE, WHITE, 92),
             ('свою', F_TITLE, GREEN, 132),
             ('операционную систему', F_SUB, WHITE, 186)])
frames += [hold] * 18
frames += fade(frames[-1], card([('с нуля. без Linux.', F_SUB, GREEN, 132),
                                 ('RanD OS 3.13', F_TITLE, WHITE, 158)]), 6)

# ---- 2. boot + installer ----
f2 = card([('с нуля. без Linux.', F_SUB, GREEN, 132),
           ('RanD OS 3.13', F_TITLE, WHITE, 158)])
frames += [f2] * 12

for name, cap in (('installer.png', 'свой загрузчик · без GRUB'),
                  ('installer.png', 'установка или live-режим')):
    try:
        shot = load(name)
    except Exception:
        continue
    seq = [caption(f, cap) for f in ken_burns(shot, 10)]
    frames += fade(frames[-1], seq[0], 4) + seq

# ---- 3. desktop / apps ----
for name, cap, sub in (('desktop.png', 'рабочий стол, окна, темы', 'мышь, иконки, Start'),
                       ('store.png', 'свои приложения (.rapp)', 'магазин и установка'),
                       ('about.png', 'x86 и x86-64', 'одно ядро, две сборки')):
    try:
        shot = load(name)
    except Exception:
        continue
    seq = [caption(f, cap, sub) for f in ken_burns(shot, 12, 1.06, 1.0)]
    frames += fade(frames[-1], seq[0], 4) + seq

# ---- 4. outro ----
end1 = card([('ISO + загрузочный диск', F_SUB, GREEN, 96),
             ('x86 · x86-64', F_TITLE, WHITE, 126)], dots=0)
end2 = card([('ISO + загрузочный диск', F_SUB, GREEN, 96),
             ('x86 · x86-64', F_TITLE, WHITE, 126),
             ('github.com/solarsolaroff-creator', F_TINY, GREY, 186),
             ('/RanD-OS', F_TINY, GREY, 204)], dots=3)
frames += fade(frames[-1], end1, 4) + [end1] * 10
frames += fade(end1, end2, 5) + [end2] * 40

# ---- export ----
pal = [f.convert('P', palette=Image.ADAPTIVE, colors=128) for f in frames]
pal[0].save(OUT, save_all=True, append_images=pal[1:], duration=70,
            loop=0, optimize=True, disposal=2)
print('promo:', OUT, len(frames), 'frames', os.path.getsize(OUT) // 1024, 'KiB')
