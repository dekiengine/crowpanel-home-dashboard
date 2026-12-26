"""The photos the panel shows while nobody uses it, made to fit.

Reads tools/photos/<id>.jpg (from Unsplash, see CREDITS.md) and writes
assets/pictures/<id>.asset: a PNG of 256 colours, which is a quarter of what the
same picture takes as a sprite. The panel reads it at the size it needs
(src/art/Picture.h), and puts the photographer's name on it as a label
(src/art/Gallery.cpp).

    python tools/make_pictures.py [sheet.png]
"""

import base64
import hashlib
import io
import json
import os
import sys

from PIL import Image, ImageOps

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PHOTOS = os.path.join(ROOT, 'tools', 'photos')
OUT = os.path.join(ROOT, 'assets', 'pictures')
W, H = 1024, 600
# As much of a string as Deki's reader takes at once
CHUNK = 60000

# The same ids as kPhotos in src/art/Gallery.cpp
IDS = ['torii', 'karst_hills', 'autumn_pavilion', 'snow_shrine', 'stone_pillars', 'hanok_roof', 'koi_pond',
       'winter_lake', 'blue_ridges', 'pagoda', 'garden_pond', 'misty_pines']


def guid(name):
    h = hashlib.md5(('home-demo:picture:' + name).encode()).hexdigest()
    return '-'.join((h[:8], h[8:12], h[12:16], h[16:20], h[20:32]))


def small_png(im):
    """256 colours of its own, with the steps between them broken up."""
    best = im.quantize(256, method=Image.Quantize.MEDIANCUT, kmeans=2)
    best = im.quantize(palette=best, dither=Image.Dither.FLOYDSTEINBERG)
    out = io.BytesIO()
    best.save(out, 'PNG', optimize=True)
    return out.getvalue()


def main():
    os.makedirs(OUT, exist_ok=True)
    shown, total = [], 0
    for name in IDS:
        im = Image.open(os.path.join(PHOTOS, name + '.jpg')).convert('RGB')
        png = small_png(ImageOps.fit(im, (W, H), Image.LANCZOS))
        total += len(png)
        text = base64.b64encode(png).decode()
        asset = {'formatVersion': 1, 'type': 'HomePicture',
                 'png': [text[i:i + CHUNK] for i in range(0, len(text), CHUNK)]}
        path = os.path.join(OUT, name + '.asset')
        with open(path, 'w', encoding='utf-8', newline='\n') as f:
            json.dump(asset, f)
        with open(path + '.data', 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'formatVersion': 1, 'guid': guid(name)}, f, indent=2)
        print('%-15s %4d KB  %s' % (name, len(png) // 1024, guid(name)))
        shown.append(Image.open(io.BytesIO(png)).convert('RGB'))
    print('all: %d KB' % (total // 1024))
    if len(sys.argv) > 1:
        sheet = Image.new('RGB', (2 * 778 + 10, (len(shown) + 1) // 2 * 460 + 10), (30, 30, 32))
        for i, im in enumerate(shown):
            sheet.paste(im.resize((768, 450), Image.LANCZOS), (10 + (i % 2) * 778, 10 + (i // 2) * 460))
        sheet.save(sys.argv[1])


if __name__ == '__main__':
    main()
