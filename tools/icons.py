"""The panel's icons: one set, drawn alike.

Each icon is white on clear, tinted in the engine. On a 24-unit grid, with a
1.8-unit outline and round ends throughout; closed shapes are also filled at
28% (duotone), which reads as a light inside under the tint. Drawn 8 times
larger and averaged down, so the edges stay smooth at 32 pixels.

    python -c "import make_art, icons; icons.render_all(make_art.save)"
"""

import math

from PIL import Image, ImageChops, ImageDraw, ImageFilter

# Pixels: the largest the scene draws them. Smaller ones are shrunk (gen_scene.sprite)
SIZE = 48
# Those a warning shows large (WarningPage), and how large
LARGE = ('drop', 'flame', 'cloud')
# The sky of now, which comes in large on the weather page
SKY_SIZE = 106
SKIES = ('sun', 'moon', 'cloud_sun', 'cloud', 'rain', 'snow', 'bolt', 'wind')
LARGE_SIZE = 78
# Drawn this many times larger
OVER = 8
# Units across
GRID = 24.0
# Units
STROKE = 1.8
# How solid a shape's inside is
FILL = 1.0

PX = SIZE * OVER
# Canvas pixels a unit
K = PX / GRID


class Icon:
    def __init__(self):
        # Strokes drawn as lines
        self.lines = Image.new('L', (PX, PX), 0)
        # Closed shapes: outlined and filled
        self.shapes = Image.new('L', (PX, PX), 0)
        # Cut out of everything at the end
        self.holes = Image.new('L', (PX, PX), 0)

    # -- geometry -----------------------------------------------------------
    @staticmethod
    def P(x, y):
        return (x * K, y * K)

    @staticmethod
    def arc_pts(cx, cy, r, a0, a1, n=48):
        """Points along a circle, a0 to a1 in degrees (0 right, clockwise as on screen)."""
        steps = max(2, int(n * abs(a1 - a0) / 360) + 1)
        return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / (steps - 1))),
                 cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / (steps - 1)))) for i in range(steps)]

    # -- drawing ------------------------------------------------------------
    def line(self, pts, w=STROKE, img=None):
        """An open stroke with round ends and joins."""
        d = ImageDraw.Draw(img or self.lines)
        r = w * K / 2
        pp = [self.P(x, y) for x, y in pts]
        d.line(pp, fill=255, width=int(round(w * K)))
        for x, y in pp:
            d.ellipse([x - r, y - r, x + r, y + r], fill=255)

    def arc(self, cx, cy, r, a0, a1, w=STROKE):
        self.line(self.arc_pts(cx, cy, r, a0, a1), w)

    def shape(self, pts):
        ImageDraw.Draw(self.shapes).polygon([self.P(x, y) for x, y in pts], fill=255)

    def disc(self, cx, cy, r):
        ImageDraw.Draw(self.shapes).ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=255)

    def rect(self, x0, y0, x1, y1, r=0.0):
        ImageDraw.Draw(self.shapes).rounded_rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K - 1], radius=r * K,
                                                      fill=255)

    def cut_disc(self, cx, cy, r, img=None):
        """Takes a disc out of the shapes drawn so far (a moon's bite)."""
        ImageDraw.Draw(img or self.shapes).ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=0)

    def hole(self, pts=None, disc=None, w=None):
        """Cut out of the finished icon: a gap, so lines read apart."""
        d = ImageDraw.Draw(self.holes)
        if disc:
            cx, cy, r = disc
            d.ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=255)
        if pts:
            self.line(pts, w or STROKE, self.holes)

    # -- result ---------------------------------------------------------------
    def render(self, side=SIZE):
        # The shapes' outline: each shape less itself shrunk by a stroke.
        size = int(round(STROKE * K)) | 1
        inner = self.shapes.filter(ImageFilter.MinFilter(size))
        outline = ImageChops.subtract(self.shapes, inner)
        fill = inner.point(lambda v: int(v * FILL))
        a = ImageChops.lighter(ImageChops.lighter(outline, fill), self.lines)
        a = ImageChops.subtract(a, self.holes)
        a = a.resize((side, side), Image.BOX)
        img = Image.new('RGBA', (side, side), (255, 255, 255, 0))
        img.putalpha(a)
        return img


# ---------------------------------------------------------------------------
# The icons

def bulb(i):
    # The glass: a round top narrowing to the neck, then the base's two rings.
    pts = i.arc_pts(12, 9.6, 6.6, 145, 395)
    pts += [(14.7, 15.4), (14.7, 17.2), (9.3, 17.2), (9.3, 15.4)]
    i.shape(pts)
    i.line([(9.6, 19.6), (14.4, 19.6)])
    i.line([(10.8, 21.8), (13.2, 21.8)])
    i.line([(10.6, 12.2), (12, 13.8), (13.4, 12.2)], w=1.3)


def sun(i):
    i.disc(12, 12, 4.6)
    for a in range(0, 360, 45):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        i.line([(12 + 7.6 * c, 12 + 7.6 * s), (12 + 9.9 * c, 12 + 9.9 * s)])


def moon(i):
    i.disc(11, 13, 8.6)
    i.cut_disc(16.4, 8.2, 7.4)
    # Two small stars in the bite.
    for cx, cy, r in ((18.4, 13.6, 1.7), (14.6, 4.4, 1.2)):
        i.line([(cx - r, cy), (cx + r, cy)], w=1.3)
        i.line([(cx, cy - r), (cx, cy + r)], w=1.3)


def film(i):
    # A clapperboard: the board, and its striped clapper on top.
    i.rect(3.5, 9.4, 20.5, 20.6, 2.2)
    i.shape([(3.4, 4.8), (19.8, 2.4), (20.4, 6.2), (4.0, 8.6)])
    for x in (8.0, 12.2, 16.4):
        i.hole(pts=[(x, 3.6), (x + 1.4, 7.6)], w=1.2)
    i.line([(7.5, 14.0), (16.5, 14.0)], w=1.3)


def away(i):
    # A suitcase: away from home.
    i.rect(3.6, 8.0, 20.4, 20.4, 2.6)
    i.line([(9.0, 8.0), (9.0, 5.6), (15.0, 5.6), (15.0, 8.0)])
    i.line([(8.6, 11.2), (8.6, 17.2)], w=1.4)
    i.line([(15.4, 11.2), (15.4, 17.2)], w=1.4)


def bolt(i):
    i.shape([(13.6, 2.4), (5.0, 13.6), (11.2, 13.6), (9.8, 21.6), (19.0, 10.0), (12.6, 10.0)])


def drop(i):
    pts = [(12.0, 2.6)]
    pts += i.arc_pts(12, 14.6, 6.4, -30, 210)
    i.shape(pts)
    i.arc(12, 14.6, 3.6, 105, 165, w=1.3)


def flame(i):
    pts = [(12.0, 2.4), (16.0, 7.2), (18.4, 11.4)]
    pts += i.arc_pts(12, 15.0, 6.6, -15, 195)
    pts += [(5.6, 11.4), (8.0, 8.4), (9.4, 10.6)]
    i.shape(pts)
    # The flame inside, solid.
    inner = [(12.0, 11.0), (14.6, 14.4)] + i.arc_pts(12, 16.6, 2.9, -20, 200) + [(9.4, 14.4)]
    ImageDraw.Draw(i.lines).polygon([i.P(x, y) for x, y in inner], fill=255)


def cloud_sun(i):
    # The sun behind, its rays on the open side.
    i.disc(9.0, 9.0, 3.6)
    for a in (180, 225, 270, 315):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        i.line([(9 + 6.0 * c, 9 + 6.0 * s), (9 + 8.0 * c, 9 + 8.0 * s)])
    # The cloud over it, cut out of the sun with a gap.
    cloud = Image.new('L', (PX, PX), 0)
    d = ImageDraw.Draw(cloud)
    for cx, cy, r in ((10.2, 16.4, 3.8), (14.6, 13.2, 4.8), (18.6, 16.8, 3.4)):
        d.ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=255)
    d.rounded_rectangle([7.0 * K, 15.8 * K, 21.4 * K, 20.4 * K], radius=2.2 * K, fill=255)
    gap = cloud.filter(ImageFilter.MaxFilter(int(round(1.6 * K)) | 1))
    i.shapes = ImageChops.subtract(i.shapes, gap)
    i.lines = ImageChops.subtract(i.lines, gap)
    i.shapes = ImageChops.lighter(i.shapes, cloud)


def cloud(i, up=0.0):
    for cx, cy, r in ((7.6, 14.8, 4.2), (12.8, 10.8, 5.4), (17.6, 14.8, 3.9)):
        i.disc(cx, cy - up, r)
    i.rect(4.0, 14.0 - up, 21.2, 19.2 - up, 2.6)


def rain(i):
    cloud(i, 3.4)
    for x in (8.2, 12.8, 17.4):
        i.line([(x, 18.6), (x - 1.4, 21.6)])


def lock(i, open_=False):
    i.rect(4.6, 10.6, 19.4, 21.2, 2.6)
    if open_:
        i.line(i.arc_pts(12.4, 6.6, 4.2, 180, 360) + [(16.6, 8.4)])
        i.line([(8.2, 6.6), (8.2, 10.6)])
    else:
        i.line([(8.0, 10.6)] + i.arc_pts(12, 7.4, 4.0, 180, 360) + [(16.0, 10.6)])
    i.hole(disc=(12, 15.2, 1.3))
    i.line([(12, 15.2), (12, 17.6)], w=1.5)


def unlock(i):
    lock(i, open_=True)


def gear(i):
    teeth = []
    for n in range(8):
        for a, r in ((-15, 7.4), (-10, 9.9), (10, 9.9), (15, 7.4)):
            t = math.radians(45 * n + a)
            teeth.append((12 + r * math.cos(t), 12 + r * math.sin(t)))
    i.shape(teeth)
    i.cut_disc(12, 12, 3.6)


def picture(i):
    i.rect(3.2, 4.6, 20.8, 19.4, 2.4)
    i.hole(pts=[(4.6, 17.4), (9.2, 11.8), (12.6, 15.6), (15.0, 13.2), (19.4, 17.4)], w=3.2)
    i.line([(4.6, 17.4), (9.2, 11.8), (12.6, 15.6), (15.0, 13.2), (19.4, 17.4)])
    i.line([(15.6, 8.8), (15.7, 8.8)], w=2.6)


def pencil(i):
    # One full shape at a slant, its end set apart: it reads at 14 pixels, on
    # a badge, where an outline is a blot
    tip, length, half = (3.6, 20.4), 23.4, 2.75

    def at(along, across):
        # Along the pencil from its tip, and across it
        return (tip[0] + (along + across) * 0.7071, tip[1] + (across - along) * 0.7071)
    pts = [at(0.6, -0.6), at(half, -half), at(length - 1.4, -half), at(length - 0.4, -half + 0.4),
           at(length, -half + 1.4), at(length, half - 1.4), at(length - 0.4, half - 0.4), at(length - 1.4, half),
           at(half, half), at(0.6, 0.6), at(0.2, 0.0)]
    ImageDraw.Draw(i.lines).polygon([i.P(x, y) for x, y in pts], fill=255)
    i.hole(pts=[at(length - 4.9, -5.0), at(length - 4.9, 5.0)], w=1.5)


def shift_arrow(top, foot):
    return [(12, top), (20.4, top + 8.6), (16.0, top + 8.6), (16.0, foot), (8.0, foot), (8.0, top + 8.6), (3.6, top + 8.6)]


def shift(i):
    # Small letters: only the outline
    pts = shift_arrow(3.6, 19.6)
    i.line(pts + pts[:1])


def shift_on(i):
    pts = shift_arrow(3.6, 19.6)
    ImageDraw.Draw(i.lines).polygon([i.P(x, y) for x, y in pts], fill=255)
    i.line(pts + pts[:1])


def shift_lock(i):
    pts = shift_arrow(2.4, 16.0)
    ImageDraw.Draw(i.lines).polygon([i.P(x, y) for x, y in pts], fill=255)
    i.line(pts + pts[:1])
    i.line([(8.0, 20.8), (16.0, 20.8)], w=2.2)


def erase(i):
    pts = [(8.4, 5.4), (21.2, 5.4), (21.2, 18.6), (8.4, 18.6), (2.6, 12.0)]
    i.line(pts + pts[:1])
    i.line([(11.8, 9.4), (17.0, 14.6)])
    i.line([(17.0, 9.4), (11.8, 14.6)])


def grip(i):
    # Along a tile's round corner, to be pulled
    i.arc(12, 12, 9, 0, 90, w=3.2)


def plus(i):
    i.line([(12, 5.2), (12, 18.8)], w=2.0)
    i.line([(5.2, 12), (18.8, 12)], w=2.0)


def minus(i):
    i.line([(5.2, 12), (18.8, 12)], w=2.0)


def vacuum(i):
    # A robot vacuum from above: its body, the bumper's line, the sensor.
    i.disc(12, 12, 9.4)
    i.arc(12, 12, 6.2, 200, 340, w=1.3)
    i.hole(disc=(12, 9.0, 2.6))
    ImageDraw.Draw(i.lines).ellipse([(12 - 1.6) * K, (9 - 1.6) * K, (12 + 1.6) * K, (9 + 1.6) * K], fill=255)
    i.hole([(9.4, 16.4), (14.6, 16.4)], w=1.3)


def snow(i):
    # Three crossing arms, each with a V opening towards both tips.
    for a in (90, 30, 150):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        i.line([(12 - 9.4 * c, 12 - 9.4 * s), (12 + 9.4 * c, 12 + 9.4 * s)], w=1.7)
        for sign in (-1, 1):
            ex, ey = 12 + sign * 5.6 * c, 12 + sign * 5.6 * s
            # Towards the arm's tip
            out = math.atan2(sign * s, sign * c)
            for turn in (-1, 1):
                ang = out + turn * math.radians(42)
                i.line([(ex, ey), (ex + 2.6 * math.cos(ang), ey + 2.6 * math.sin(ang))], w=1.4)


def wifi(i, arcs=3):
    # A dot and up to three arcs over it: the signal's strength.
    ImageDraw.Draw(i.lines).ellipse([(12 - 1.9) * K, (18.4 - 1.9) * K, (12 + 1.9) * K, (18.4 + 1.9) * K], fill=255)
    for n in range(arcs):
        i.arc(12, 18.4, 5.0 + 4.6 * n, 225, 315, w=2.0)


def wifi_mid(i):
    wifi(i, 2)


def wifi_low(i):
    wifi(i, 1)


def wifi_off(i):
    wifi(i)
    i.hole(pts=[(4.2, 3.6), (19.8, 21.0)], w=4.2)
    i.line([(4.6, 4.0), (19.4, 20.6)])


def play(i):
    i.shape([(7.6, 4.6), (19.4, 12.0), (7.6, 19.4)])


def pause(i):
    i.rect(6.0, 4.8, 10.2, 19.2, 1.2)
    i.rect(13.8, 4.8, 18.0, 19.2, 1.2)


def stop(i):
    i.rect(6.0, 6.0, 18.0, 18.0, 1.8)


def next_(i, back=False):
    f = (lambda x: 24 - x) if back else (lambda x: x)
    i.shape([(f(5.0), 5.2), (f(15.0), 12.0), (f(5.0), 18.8)])
    i.line([(f(18.4), 5.2), (f(18.4), 18.8)], w=2.2)


def prev(i):
    next_(i, back=True)


def mic(i):
    i.rect(8.8, 2.8, 15.2, 14.6, 3.2)
    i.line(i.arc_pts(12, 10.6, 6.4, 0, 180))
    i.line([(12, 17.0), (12, 20.6)])
    i.line([(8.4, 20.8), (15.6, 20.8)])


def bell(i):
    pts = [(4.6, 17.2), (6.4, 14.6), (6.4, 10.4)] + i.arc_pts(12, 10.4, 5.6, 180, 360) + [(17.6, 14.6), (19.4, 17.2)]
    i.shape(pts)
    i.line(i.arc_pts(12, 19.0, 2.4, 0, 180), w=1.8)
    i.line([(12, 2.6), (12, 4.6)], w=1.8)


def plug(i):
    i.line([(8.6, 3.2), (8.6, 8.0)])
    i.line([(15.4, 3.2), (15.4, 8.0)])
    i.shape([(5.6, 8.4), (18.4, 8.4), (18.4, 11.6)] + i.arc_pts(12, 11.6, 6.4, 0, 180) + [(5.6, 11.6)])
    i.line([(12, 18.2), (12, 21.2)])


def fan(i):
    # Three blades round a hub: each a petal, wide at its tip and turned a
    # little the way it goes round
    for a in (-90, 30, 150):
        turn = math.radians(a + 24)
        c, s = math.cos(turn), math.sin(turn)
        ox, oy = 12 + 5.5 * math.cos(math.radians(a + 10)), 12 + 5.5 * math.sin(math.radians(a + 10))
        blade = []
        for n in range(48):
            t = 2 * math.pi * n / 48
            x = 4.7 * math.cos(t)
            y = 3.2 * math.sin(t) * (0.5 + 0.5 * (math.cos(t) + 1) / 2)
            blade.append((ox + x * c - y * s, oy + x * s + y * c))
        i.shape(blade)
    i.line([(12, 12), (12, 12.01)], w=3.2)


def power(i):
    i.line(i.arc_pts(12, 12.8, 8.0, -52, 232), w=2.0)
    i.line([(12, 3.2), (12, 11.4)], w=2.0)


def house(i):
    i.shape([(12, 3.4), (21.0, 11.4), (18.6, 11.4), (18.6, 20.6), (5.4, 20.6), (5.4, 11.4), (3.0, 11.4)])
    i.hole(pts=[(12, 15.6), (12, 20.6)], w=3.0)


def dots(i):
    for x in (5.4, 12.0, 18.6):
        i.disc(x, 12, 2.2)


def spark(i):
    # A four-pointed star and a small one
    star = []
    for k in range(8):
        r = 8.0 if k % 2 == 0 else 2.7
        star.append((10.6 + r * math.sin(math.pi * k / 4), 13.2 - r * math.cos(math.pi * k / 4)))
    i.shape(star)
    i.line([(19.2, 2.8), (19.2, 7.2)], w=1.6)
    i.line([(17.0, 5.0), (21.4, 5.0)], w=1.6)


def blinds(i, closed=False):
    # A blind as it hangs in a window: its rail, the slats down to where it
    # is drawn, and the cord beside them.
    i.line([(3.4, 4.6), (20.6, 4.6)], w=2.6)
    slats = (8.4, 11.6, 14.8, 18.0) if closed else (8.4, 11.6, 14.8)
    for y in slats:
        i.line([(5.4, y), (16.6, y)])
    foot = 19.6 if closed else 12.4
    i.line([(19.4, 6.4), (19.4, foot - 1.4)], w=1.5)
    i.disc(19.4, foot, 1.5)


def blinds_closed(i):
    blinds(i, True)


def speaker(i):
    i.shape([(3.6, 9.0), (8.0, 9.0), (13.0, 4.6), (13.0, 19.4), (8.0, 15.0), (3.6, 15.0)])
    i.arc(13.4, 12, 4.0, -45, 45, w=1.8)
    i.arc(13.4, 12, 7.6, -45, 45, w=1.8)


def bend(a, tip, b, soft):
    """From a to b by way of a tip that is rounded off `soft` units before it."""
    def towards(p):
        d = math.hypot(p[0] - tip[0], p[1] - tip[1])
        return (tip[0] + (p[0] - tip[0]) * soft / d, tip[1] + (p[1] - tip[1]) * soft / d)
    p, q = towards(a), towards(b)
    curve = []
    for n in range(13):
        t = n / 12
        curve.append(tuple((1 - t) ** 2 * p[k] + 2 * t * (1 - t) * tip[k] + t * t * q[k] for k in (0, 1)))
    return [a, *curve, b]


def chevron(i):
    """There is more behind this row."""
    i.line(bend((10.1, 7.8), (14.4, 12.0), (10.1, 16.2), 1.3), w=1.7)


def arrow(i, turn):
    """An arrow with a stem, up; `turn` quarters clockwise from there."""
    def at(x, y):
        for _ in range(turn):
            x, y = 24 - y, x
        return (x, y)
    i.line([at(12.0, 7.4), at(12.0, 17.2)], w=1.8)
    i.line(bend(at(7.7, 11.0), at(12.0, 6.7), at(16.3, 11.0), 0.9), w=1.8)


def up(i):
    arrow(i, 0)


def down(i):
    arrow(i, 2)


def back(i):
    arrow(i, 3)


def forward(i):
    arrow(i, 1)


def close(i):
    i.line([(8.0, 8.0), (16.0, 16.0)], w=1.8)
    i.line([(16.0, 8.0), (8.0, 16.0)], w=1.8)


def search(i):
    # A magnifier: the glass, and its handle down to the right
    i.arc(10.4, 10.4, 5.6, 0, 360)
    i.line([(14.6, 14.6), (19.0, 19.0)], w=2.0)


def check(i):
    # Room all round it: it is drawn inside a circle
    i.line([(6.6, 12.5), (10.4, 16.2), (17.4, 8.4)], w=2.3)


def solar(i):
    # A panel at a slant, its cells, and the sun over it.
    i.disc(18.2, 4.8, 2.6)
    i.shape([(5.6, 9.2), (17.6, 9.2), (20.4, 19.6), (2.8, 19.6)])
    i.hole(pts=[(11.6, 9.6), (11.6, 19.2)], w=1.2)
    i.hole(pts=[(4.4, 14.4), (18.8, 14.4)], w=1.2)
    i.line([(11.6, 19.6), (11.6, 22.0)], w=1.6)


def camera(i):
    i.rect(2.8, 6.4, 16.2, 17.6, 2.4)
    i.shape([(16.2, 10.4), (21.4, 7.2), (21.4, 16.8), (16.2, 13.6)])


def grid(i):
    # The power grid: a pylon.
    i.line([(12, 2.8), (6.4, 21.2)])
    i.line([(12, 2.8), (17.6, 21.2)])
    i.line([(4.6, 8.0), (19.4, 8.0)])
    i.line([(6.0, 13.4), (18.0, 13.4)])
    i.line([(8.0, 13.4), (16.0, 21.2)], w=1.3)
    i.line([(16.0, 13.4), (8.0, 21.2)], w=1.3)


def wind(i):
    # A blind's motor running, or air moving: three lines that curl.
    i.line([(3.4, 8.4), (14.6, 8.4)] + i.arc_pts(14.6, 5.6, 2.8, 90, -150), w=1.8)
    i.line([(3.4, 12.6), (18.6, 12.6)] + i.arc_pts(18.6, 15.4, 2.8, -90, 150), w=1.8)
    i.line([(3.4, 16.8), (10.6, 16.8)], w=1.8)


def door(i):
    i.shape([(6.2, 3.2), (17.8, 3.2), (17.8, 20.6), (6.2, 20.6)])
    i.line([(3.4, 20.8), (20.6, 20.8)])
    i.hole([(14.4, 12.2), (14.4, 12.21)], w=2.4)


def window(i):
    i.rect(4.2, 3.6, 19.8, 20.4, 1.6)
    i.hole([(12, 4.4), (12, 19.6)])
    i.hole([(5.0, 12), (19.0, 12)])


def thermo(i):
    i.shape(i.arc_pts(12, 5.8, 2.9, 180, 360) + i.arc_pts(12, 16.6, 4.5, -50, 230))
    i.line([(12, 9.0), (12, 16.6)], w=2.0)
    i.line([(12, 16.6), (12, 16.61)], w=4.2)


def gauge(i):
    i.arc(12, 13.6, 8.6, -205, 25)
    i.line([(12, 13.6), (15.8, 9.2)], w=2.2)
    i.line([(12, 13.6), (12, 13.61)], w=3.6)


def person(i):
    i.disc(12, 7.6, 4.0)
    i.shape(i.arc_pts(12, 20.4, 7.8, 180, 360))


def shield(i):
    i.shape([(12, 2.8), (19.6, 5.8), (19.6, 11.6), (17.6, 16.4), (12, 21.2), (6.4, 16.4), (4.4, 11.6), (4.4, 5.8)])
    i.line([(8.8, 11.8), (11.2, 14.2), (15.4, 9.4)])


def leaf(i):
    i.shape([(20.2, 3.8), (20.4, 10.0), (18.4, 15.0), (14.2, 17.8), (9.6, 17.6), (6.4, 14.4), (6.2, 9.8),
             (9.0, 6.0), (14.0, 4.2)])
    i.line([(3.6, 20.6), (14.6, 9.6)])


def washer(i):
    i.rect(4.4, 2.8, 19.6, 21.2, 2.2)
    i.hole(i.arc_pts(12, 13.6, 4.2, 0, 360))
    i.hole([(7.8, 6.2), (7.8, 6.21)], w=2.2)
    i.hole([(12.6, 6.2), (16.2, 6.2)])


def car(i):
    i.shape([(3.0, 17.0), (3.0, 12.0), (5.2, 11.0), (7.4, 6.2), (16.6, 6.2), (18.8, 11.0), (21.0, 12.0), (21.0, 17.0)])
    i.line([(5.6, 11.2), (18.4, 11.2)])
    i.line([(7.0, 17.6), (7.0, 18.8)], w=3.4)
    i.line([(17.0, 17.6), (17.0, 18.8)], w=3.4)


def tv(i):
    i.rect(2.8, 4.4, 21.2, 17.0, 2.0)
    i.line([(8.0, 20.6), (16.0, 20.6)])


def calendar(i):
    # A page with its rings over it, and the day marked
    i.rect(3.4, 5.2, 20.6, 20.4, 2.4)
    i.hole(pts=[(3.4, 9.6), (20.6, 9.6)], w=1.4)
    i.line([(8.2, 3.2), (8.2, 6.6)])
    i.line([(15.8, 3.2), (15.8, 6.6)])
    i.line([(8.6, 14.8), (8.6, 14.8)], w=2.6)
    i.line([(12.0, 14.8), (12.0, 14.8)], w=2.6)
    i.line([(15.4, 14.8), (15.4, 14.8)], w=2.6)


def list_(i):
    # Three lines, each with its dot
    for y in (6.4, 12.0, 17.6):
        i.line([(4.6, y), (4.6, y)], w=2.8)
        i.line([(9.0, y), (19.8, y)])


def star(i):
    pts = []
    for k in range(10):
        r, a = (9.4 if k % 2 == 0 else 4.4), math.radians(-90 + 36 * k)
        pts.append((12 + r * math.cos(a), 12.6 + r * math.sin(a)))
    i.shape(pts)


def rooms(i):
    # Four tiles
    for x in (3.0, 13.2):
        for y in (3.0, 13.2):
            i.rect(x, y, x + 7.8, y + 7.8, 2.2)


def brush(i):
    # A painter's palette, with four colours on it
    i.disc(12, 12, 9.6)
    i.hole(disc=(17.4, 17.8, 3.0))
    for x, y in ((7.4, 12.6), (9.4, 7.8), (14.4, 7.2), (17.4, 11.0)):
        i.hole(disc=(x, y, 1.6))


def clock(i):
    i.disc(12, 12, 9.4)
    i.hole([(12, 6.8), (12, 12), (15.6, 14.2)], w=1.7)


def help_(i):
    i.disc(12, 12, 9.4)
    i.hole(i.arc_pts(12, 9.6, 2.7, 180, 400) + [(12, 13.6)], w=1.7)
    i.hole([(12, 16.9), (12, 16.95)], w=2.0)


def again(i):
    # Most of a circle, and the arrow's head where it comes round
    i.arc(12, 12.4, 7.8, -30, 265)
    x, y = i.arc_pts(12, 12.4, 7.8, -30, 265)[-1]
    for turn in (138, 222):
        a = math.radians(265 + 90 + turn)
        i.line([(x, y), (x + 4.0 * math.cos(a), y + 4.0 * math.sin(a))])


ICONS = {
    'gear': gear, 'pencil': pencil, 'picture': picture, 'up': up, 'down': down, 'door': door, 'window': window, 'thermo': thermo, 'gauge': gauge, 'person': person, 'shield': shield,
    'leaf': leaf, 'washer': washer, 'car': car, 'tv': tv, 'star': star, 'calendar': calendar, 'list': list_,
    'bulb': bulb, 'sun': sun, 'moon': moon, 'film': film, 'away': away, 'bolt': bolt, 'drop': drop,
    'flame': flame, 'cloud_sun': cloud_sun, 'cloud': cloud, 'rain': rain, 'clock': clock, 'brush': brush, 'rooms': rooms, 'help': help_, 'again': again,
    'lock': lock, 'unlock': unlock, 'plus': plus, 'minus': minus,
    'vacuum': vacuum, 'snow': snow, 'wifi': wifi, 'wifi_mid': wifi_mid, 'wifi_low': wifi_low,
    'wifi_off': wifi_off, 'play': play, 'pause': pause, 'next': next_, 'prev': prev, 'mic': mic, 'bell': bell,
    'house': house, 'stop': stop, 'forward': forward, 'dots': dots, 'blinds': blinds, 'blinds_closed': blinds_closed, 'speaker': speaker, 'chevron': chevron, 'back': back,
    'close': close, 'check': check, 'search': search, 'solar': solar, 'camera': camera, 'grid': grid, 'wind': wind,
    'plug': plug, 'fan': fan, 'power': power, 'spark': spark,
    'shift': shift, 'shift_on': shift_on, 'shift_lock': shift_lock, 'erase': erase, 'grip': grip,
}


def render(name, side=SIZE):
    i = Icon()
    ICONS[name](i)
    return i.render(side)


def render_all(save):
    for name in ICONS:
        # Drawn at many sizes, all smaller: shrunk softly, or thin lines break
        save(render(name), 'icon_' + name, filter='Trilinear')
    for name in LARGE:
        save(render(name, LARGE_SIZE), 'large_' + name)
    for name in SKIES:
        save(render(name, SKY_SIZE), 'sky_' + name, filter='Trilinear')


def sheet(path):
    """Every icon, white and tinted, large and at size, on the panel's colours."""
    names = list(ICONS)
    cell = 112
    s = Image.new('RGB', (cell * 8, (cell + 50) * ((len(names) + 7) // 8)), (17, 24, 36))
    d = ImageDraw.Draw(s)
    for n, name in enumerate(names):
        im = render(name)
        big = im.resize((SIZE * 3, SIZE * 3), Image.LANCZOS)
        x, y = (n % 8) * cell, (n // 8) * (cell + 50)
        s.paste(big, (x + 8, y + 8), big)
        tinted = Image.new('RGBA', im.size, (255, 180, 84, 255))
        tinted.putalpha(im.getchannel('A'))
        s.paste(im, (x + 14, y + 112), im)
        s.paste(tinted, (x + 54, y + 112), tinted)
        d.text((x + 8, y + 96), name, fill=(150, 160, 180))
    s.save(path)


if __name__ == '__main__':
    import sys
    sheet(sys.argv[1] if len(sys.argv) > 1 else 'icons_sheet.png')
