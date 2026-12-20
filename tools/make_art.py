"""Draws the panel's art: the icons (icons.py), the glow behind a lit button,
and the pages' backdrops and pictures (page_art.py). Run from anywhere; writes
into assets/sprites/home.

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


def backdrop(cards):
    """The screen behind `cards` (screen pixels), the cards baked in: near
    black with soft glows of colour, dithered so RGB565 shows no bands. The
    whole 1024x600 screen."""
    import numpy as np
    w, h = 1024, 600
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    out = np.zeros((h, w, 3), np.float32) + np.array([8, 11, 18], np.float32)
    for cx, cy, r, col in ((140, 30, 560, (34, 86, 150)), (990, 610, 520, (92, 52, 150)),
                           (560, 330, 640, (16, 64, 78))):
        g = np.exp(-((xx - cx) ** 2 + (yy - cy) ** 2) / (r * r) * 2.2)
        out += g[..., None] * np.array(col, np.float32) * 0.55
    k = 4
    mask = Image.new('L', (w * k, h * k), 0)
    edge = Image.new('L', (w * k, h * k), 0)
    md, ed = ImageDraw.Draw(mask), ImageDraw.Draw(edge)
    for x0, y0, x1, y1 in cards:
        md.rounded_rectangle([x0 * k, y0 * k, x1 * k - 1, y1 * k - 1], radius=18 * k, fill=255)
        ed.rounded_rectangle([x0 * k, y0 * k, x1 * k - 1, y1 * k - 1], radius=18 * k, outline=255, width=k)
    mask = np.asarray(mask.resize((w, h), Image.LANCZOS)).astype(np.float32)[..., None] / 255.0
    edge = np.asarray(edge.resize((w, h), Image.LANCZOS)).astype(np.float32)[..., None] / 255.0
    card = np.array([17, 24, 36], np.float32)
    out = out * (1 - mask * 0.84) + card * mask * 0.84
    # A faint sheen down each card, lighter at the top.
    sheen = np.clip(1.0 - yy / h, 0, 1)[..., None] * 6.0
    out += mask * sheen
    out = out * (1 - edge * 0.10) + 255.0 * edge * 0.10
    out += np.random.default_rng(3).uniform(-3.5, 3.5, out.shape)
    return Image.fromarray(out.clip(0, 255).astype(np.uint8))


def main():
    os.makedirs(OUT, exist_ok=True)
    import icons
    icons.render_all(save)
    soft_glow()
    haze()
    # The pages' backdrops, the header's, and the second page's pictures.
    import page_art
    page_art.main()
    print('art written to', OUT)


if __name__ == '__main__':
    main()
