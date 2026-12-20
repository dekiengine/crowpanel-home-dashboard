"""The panel's pages and the pictures on them.

The screen behind the cards is drawn once, glows and all (make_art.backdrop),
then cut up: the header strip, which stays put, and a picture for each page
under it. The room's card is a picture of its own, as the pages of tiles
across the screen go without it. The cards of the page "More" the panel paints
itself, for those a home has (src/art/Glass.cpp).

    python page_art.py
"""
import os

import numpy as np
from PIL import Image

import make_art
from make_art import OUT, save

W, H = 1024, 600
# The header strip's height: the pages are below it
HEADER = 84
# The pieces lie over each other by this much: scaled to another screen, edges that
# only touch would leave a line between them
LAP = 4

# The picked room
ROOM_CARD = (632, 84, 1004, 584)
# The side menu is left of the pages
MENU_W = 92

WIFI_CARD = (20, 84, 1004, 584)

rng = np.random.default_rng(7)


# ---------------------------------------------------------------------------
# The screen behind the cards, cut up.

def pages():
    home = make_art.backdrop([])
    save(home.crop((0, 0, W, HEADER)), 'bg_header')
    save(home.crop((0, HEADER - LAP, MENU_W, H)), 'bg_rail')
    save(home.crop((MENU_W - LAP, HEADER - LAP, W, H)), 'bg_home')
    # Above and below, on a screen squarer than this one: the edge rows, drawn
    # on upwards and downwards
    for name, y0 in (('bg_above', 0), ('bg_below', H - 8)):
        rows = np.asarray(home.crop((0, y0, W, y0 + 8)).convert('RGB')).astype(np.float32).mean(axis=0)
        wide = np.repeat(rows[None], 100, 0) + rng.uniform(-3.5, 3.5, (100, W, 3))
        save(Image.fromarray(wide.clip(0, 255).astype(np.uint8)), name)
    # A little over the card's edges, which are soft
    save(make_art.backdrop([ROOM_CARD]).crop((628, HEADER, 1008, 588)), 'room_card')
    # Where tiles go on below: over what is under them, and at the foot of the page
    for name, x0, x1, foot in (('fade_low_left', 96, 624, 508), ('fade_low_right', 624, 1008, 508),
                               ('fade_left', 96, 624, 584), ('fade_right', 624, 1008, 584)):
        fade = home.crop((x0, foot - 40, x1, foot + 2)).convert('RGBA')
        ramp = np.clip(np.arange(42) / 36.0, 0, 1) ** 1.3 * 255.0
        fade.putalpha(Image.fromarray(np.repeat(ramp[:, None], fade.width, 1).astype(np.uint8)))
        save(fade, name)
    # The Wi-Fi page: one card over the whole page.
    wifi = make_art.backdrop([WIFI_CARD])
    save(wifi.crop((0, HEADER - LAP, W, H)), 'bg_wifi')


def main():
    os.makedirs(OUT, exist_ok=True)
    pages()
    print('pages written to', OUT)


if __name__ == '__main__':
    main()
