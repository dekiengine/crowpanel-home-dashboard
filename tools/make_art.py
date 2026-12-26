"""Draws the panel's art: the icons (icons.py), the glow behind a lit button
and a few soft shapes. Run from anywhere; writes into assets/sprites/home.

Each PNG gets a .data file with a GUID derived from its name, so the scene
generator can refer to it before the editor has seen it.
"""
import json
import math
import os

from PIL import Image, ImageDraw, ImageFilter

from dekiguid import det_guid

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'assets', 'sprites', 'home')


def write_data(path, seed, filter=None):
    with open(path + '.data', 'w', encoding='utf-8', newline='\n') as f:
        data = {'formatVersion': 1, 'guid': det_guid('home-demo:' + seed)}
        if filter:
            data['settings'] = {'texture': {'filter': filter}}
        json.dump(data, f, indent=2)


def save(img, name, size=None, filter=None):
    if size:
        img = img.resize(size, Image.LANCZOS)
    path = os.path.join(OUT, name + '.png')
    img.save(path, optimize=True)
    write_data(path, name, filter)
    return path


def soft_glow():
    """A round soft white glow, tinted in the engine: behind a lit icon or a picked chip."""
    n = 96
    img = Image.new('L', (n, n), 0)
    d = ImageDraw.Draw(img)
    for i in range(48):
        r = 48 - i
        d.ellipse([48 - r, 48 - r, 48 + r, 48 + r], fill=int(255 * (i / 48) ** 2.2))
    img = img.filter(ImageFilter.GaussianBlur(3))
    out = Image.new('RGBA', (n, n), (255, 255, 255, 0))
    out.putalpha(img)
    save(out, 'glow')


def haze():
    """A soft white haze in the top right corner, tinted in the engine: behind the name on a photo."""
    w, h = 420, 120
    img = Image.new('L', (w, h), 0)
    px = img.load()
    for y in range(h):
        for x in range(w):
            # How far from where the letters are
            away = math.hypot(max(0, 165 - x) / 165, max(0, y - 48) / 72)
            t = max(0.0, 1.0 - away)
            px[x, y] = round(255 * t * t * (3 - 2 * t))
    out = Image.new('RGBA', (w, h), (255, 255, 255, 0))
    out.putalpha(img)
    save(out, 'haze')


def fades():
    """White that comes in from the top, tinted in the engine as the page is:
    over the tiles that go on below. The screen has few colours, and however
    little of it there is takes a whole step of them: a line where it begins.
    So there is more of it here and less there, and none at all at first."""
    order = [[0]]
    for _ in range(3):
        order = ([[4 * v for v in row] + [4 * v + 2 for v in row] for row in order] +
                 [[4 * v + 3 for v in row] + [4 * v + 1 for v in row] for row in order])
    for name, w in (('fade_wide', 540), ('fade_narrow', 384)):
        img = Image.new('RGBA', (w, 42), (255, 255, 255, 0))
        px = img.load()
        for y in range(42):
            # It begins and ends softly: a steep end is a line, too
            t = min(1.0, y / 38)
            a = 255 * t * t * (3 - 2 * t)
            by = min(48.0, 255 - a)
            for x in range(w):
                px[x, y] = (255, 255, 255, max(0, round(a + (order[y % 8][x % 8] / 64 - 0.8) * by)))
        save(img, name)


def rainbow():
    """All colours round a middle, for the piece that stands for one's own (ColourScreens)."""
    w, h, k = 72, 118, 4
    img = Image.new('RGB', (w, h))
    stops = ((232, 96, 74), (233, 178, 60), (95, 165, 107), (62, 134, 201), (125, 92, 198), (215, 80, 127))
    px = img.load()
    for y in range(h):
        for x in range(w):
            t = (math.degrees(math.atan2(x - w / 2, h / 2 - y)) - 200) % 360 / 360 * len(stops)
            c, n = stops[int(t) % len(stops)], stops[(int(t) + 1) % len(stops)]
            px[x, y] = tuple(round(a + (b - a) * (t % 1)) for a, b in zip(c, n))
    mask = Image.new('L', (w * k, h * k), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w * k - 1, h * k - 1], radius=14 * k, fill=255)
    img = img.convert('RGBA')
    img.putalpha(mask.resize((w, h), Image.LANCZOS))
    save(img, 'rainbow')


def main():
    os.makedirs(OUT, exist_ok=True)
    import icons
    icons.render_all(save)
    soft_glow()
    haze()
    fades()
    rainbow()
    print('art written to', OUT)


if __name__ == '__main__':
    main()
