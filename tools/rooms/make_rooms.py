"""Makes the pictures of the room tiles of the renders of room_models.py.

make_rooms.py <folder of the renders>: each is cut to what is on it and put in
the middle of a picture of one size, assets/sprites/home/room_<name>.png.
"""
import os
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from make_art import save  # noqa: E402

WIDE, TALL = 156, 138

if __name__ == '__main__':
    for file in sorted(os.listdir(sys.argv[1])):
        name, kind = os.path.splitext(file)
        if kind != '.png':
            continue
        art = Image.open(os.path.join(sys.argv[1], file)).convert('RGBA')
        art = art.crop(art.getchannel('A').point(lambda a: 255 if a > 8 else 0).getbbox())
        by = min(WIDE / art.width, TALL / art.height)
        art = art.resize((round(art.width * by), round(art.height * by)), Image.LANCZOS)
        out = Image.new('RGBA', (WIDE, TALL), (100, 112, 135, 0))
        out.paste(art, ((WIDE - art.width) // 2, (TALL - art.height) // 2))
        # Drawn at the size of the tile: shrunk softly
        save(out, 'room_' + name, filter='Trilinear')
        print('room_' + name)
