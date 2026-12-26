"""Writes assets/scenes/home.scene: the smart home panel at 1024x600.

Everything is laid out in screen pixels (top left 0,0) and turned into the
scene's meters here (16 pixels a meter, the centre of the screen at 0,0, y up).
SmartHome (src/SmartHome.cpp) finds the objects by name, so names matter.
"""
import json
import math
import os

from dekiguid import det_guid

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PPM = 16.0
SW, SH = 1024, 600
# How far past the layout a squarer screen shows, above and below (320x240: 84)
PAST = 100

FONT = {
    'semibold': 'e1e06287-b019-61ae-bd41-ff34848dd3f7',
    'medium': '7cda8d97-3f08-ad42-f7d6-c33f32324c4d',
    'regular': '4a890690-7273-1ac4-57ec-363d59917d01',
    # Jost, for what is written on the photos
    'art': '019689ea-3c7f-4f96-b95a-ef5e6b3291a9',
}

# The panel's first colours: ScenePalette in src/common/Theme.cpp has the same,
# and the panel takes them to the ones somebody picked (src/common/Look.cpp)
BG = '#D6CEC5FF'
# The same, for a picture that fades into it (Palette::Fade)
FADE = '#D7D0C7FF'
CHIP = '#F4F0E8FF'
TRACK = '#DCD8D1FF'
# What a bar or a dial runs in, on a card
GROOVE = '#BCB8B2FF'
# A button that is only its words: its face shows nothing
CLEAR = '#F4F0E800'
TEXT = '#1D1A18FF'
DIM = '#73706BFF'
SOFT = '#55524EFF'
TOLD = '#3B3835FF'
ACCENT = '#EC5A24FF'
# On what is in that colour
DARK_TEXT = '#FFFEFCFF'
BADGE = '#E1DDD5FF'
POPUP = '#F4F0E7FF'
AMBER = '#B95A06FF'
COOL = '#1F6FB8FF'
GREEN = '#237D48FF'
RED = '#C82A2AFF'
# On photos, whatever the colours are
WHITE = '#F4F6FAFF'

# The side of an icon's picture (icons.SIZE)
ICON = 48.0
SKY = 106.0
# What a page of the menu or a tile can have for an icon
ICON_ART = ('house', 'bulb', 'flame', 'blinds', 'plug', 'fan', 'dots', 'star', 'leaf', 'car', 'door', 'window', 'lock',
            'unlock', 'shield', 'camera', 'person', 'washer', 'tv', 'film', 'play', 'pause', 'bell', 'drop', 'thermo',
            'gauge', 'bolt', 'solar', 'sun', 'moon', 'cloud_sun', 'wind', 'snow', 'vacuum', 'wifi', 'spark', 'close', 'plus', 'picture',
            'pencil', 'up', 'down', 'stop', 'prev', 'next', 'power', 'calendar', 'list', 'check', 'forward', 'back',
            'cloud', 'rain', 'clock', 'help', 'again', 'brush', 'rooms', 'away')


# The header's height: the pages are under it
HEADER = 84
PAGE_CY = (HEADER + SH) / 2
# The backdrops lie over each other a little
LAP = 4
BACK_CX = 558 - LAP / 2
BACK_CY = PAGE_CY - LAP / 2
# The tiles' page is between these; the side menu is left of it
LEFT, RIGHT = 92, 1008

_next_id = [1]


def new_id():
    _next_id[0] += 1
    return _next_id[0]


def m(px):
    return px / PPM


def sprite_guid(name):
    return det_guid('home-demo:' + name) if name else ''


def font(kind, size):
    # One file of outlines for every size (Any Size), so a text is drawn sharp
    # on a smaller screen too
    src = FONT[kind]
    return {'guid': det_guid(src + ':outline'), 'source': src}


class Obj:
    def __init__(self, name, cx, cy, parent=None):
        self.id = new_id()
        self.name = name
        # Screen pixels, the object's centre
        self.cx, self.cy = cx, cy
        self.parent = parent
        self.components = []
        self.children = []
        self.active = True
        self.rotation = 0.0
        self.scale = 1.0
        if parent:
            parent.children.append(self)

    def add(self, type_, **props):
        self.components.append({'type': type_, 'properties': props})
        return self

    def json(self):
        if self.parent:
            x, y = m(self.cx - self.parent.cx), m(self.parent.cy - self.cy)
        else:
            x, y = m(self.cx - SW / 2), m(SH / 2 - self.cy)
        # What is under an object grows and shrinks with it
        assert self.scale == 1.0 or not self.children, self.name
        children = [c.json() for c in self.children]
        if layered(self):
            children.append(layers())
        return {
            'active': self.active,
            'children': children,
            'components': self.components,
            'id': self.id,
            'name': self.name,
            'transform': {'rotation': self.rotation, 'scaleX': self.scale, 'scaleY': self.scale, 'x': x, 'y': y},
        }


def layered(o):
    """What is large enough to be cut from the plate."""
    if len(o.components) < 2 or o.components[0]['type'] != 'CeramicComponent' or o.scale != 1.0:
        return False
    size = o.components[1]['properties']
    return not o.components[0]['properties'].get('carved') and size['width'] >= m(90) and size['height'] >= m(44)


def layers():
    """The child that draws it then (src/common/CeramicLayersComponent.h)."""
    return {
        'active': True,
        'children': [],
        'components': [{'type': 'CeramicLayersComponent',
                        'properties': dict(sortingOrder=-1000, alphaMode='Blend', ignoreClip=False)}],
        'id': new_id(),
        'name': 'Ceramic',
        'transform': {'rotation': 0.0, 'scaleX': 1.0, 'scaleY': 1.0, 'x': 0.0, 'y': 0.0},
    }


TOP = []
# Objects made without a parent go into this group, when there is one
GROUP = [None]


def obj(name, cx, cy, parent=None):
    parent = parent or GROUP[0]
    o = Obj(name, cx, cy, parent)
    if not parent:
        TOP.append(o)
    return o


def group(name, cx, cy, parent=None):
    """An empty object the next objects go under, so a part of the panel can be moved as one."""
    GROUP[0] = None
    g = obj(name, cx, cy, parent)
    GROUP[0] = g
    return g


# What there is to pick from: kTileColours and kButtonColours in src/common/Theme.h
TILE_COLOURS = ('#F4F0E8FF', '#E6D3B6FF', '#C8D3BCFF', '#C3D3DFFF', '#EED0C8FF', '#262930FF')
BUTTON_COLOURS = ('#EC5A24FF', '#F0B32EFF', '#3C7F5BFF', '#2E66D0FF', '#7A52C8FF', '#D8436EFF')
CERAMIC = {c[:7] for c in (CHIP, ACCENT, POPUP, RED, TRACK)}
# What always lies on the plain page, and how many pixels of it are free below
# for a shadow, less the two the next one's own light takes: these are drawn
# with the page painted behind them (CeramicComponent)
ON_PAGE = (('Tile ', 10), ('Face', 4), ('Scene ', 8), ('Setup icon ', 6), ('Setup picture ', 6), ('Colour card ', 6))
# A field to type in lies in the page, not on it
FLAT = ('Box', 'Setup pad box', 'Setup search')


def page_below(o):
    for name, below in ON_PAGE:
        if o.name == name or name.endswith(' ') and o.name.startswith(name) and o.name[len(name):].isdigit():
            return below
    return 0


def shape(o, w, h, color, kind='Rectangle', radius=0.0, line=0.0, order=0, flat=False, **extra):
    props = dict(kind=kind, width=m(w), height=m(h), color=color, cornerRadius=m(radius), lineWidth=m(line),
                 sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    props.update(extra)
    # What is large enough is ceramic: a component before the shape, which has
    # the size and the colour (src/common/CeramicComponent.h)
    if (not flat and color[:7] in CERAMIC and color[7:] in ('FF', '00') and kind in ('Rectangle', 'Ellipse') and line == 0.0 and
            min(w, h) >= 36 and o.name not in FLAT and not o.components):
        o.add('CeramicComponent', speckles=0, pageBelow=page_below(o), sortingOrder=order, alphaMode='Blend',
              ignoreClip=False)
    return o.add('Deki2D::ShapeComponent', **props)


def rect(name, x0, y0, x1, y1, color, radius=0.0, order=0, parent=None, **extra):
    o = obj(name, (x0 + x1) / 2, (y0 + y1) / 2, parent)
    shape(o, x1 - x0, y1 - y0, color, radius=radius, order=order, **extra)
    return o


def carved(name, cx, cy, w, h, color=GROOVE, radius=0.0, order=0, parent=None, **arc):
    """Pressed into the ceramic: what a slider, a level or a dial runs in."""
    o = obj(name, cx, cy, parent)
    o.add('CeramicComponent', speckles=0, carved=True, sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    shape(o, w, h, color, radius=radius, order=order, **arc)
    return o


def walls(name, cx, cy, w, h, radius=0.0, order=0, parent=None, brow=False, **arc):
    """The shade and the light at the walls of what is carved, over what fills it."""
    o = obj(name, cx, cy, parent)
    o.add('CeramicComponent', speckles=0, carved=True, shade=True, brow=brow, sortingOrder=order, alphaMode='Blend',
          ignoreClip=False)
    shape(o, w, h, GROOVE, radius=radius, order=order, **arc)
    return o


def grip(name, cx, cy, w, h, order=0, parent=None, color=CHIP):
    """What a finger takes hold of: it stands out of what it runs in, however small it is."""
    o = obj(name, cx, cy, parent)
    o.add('CeramicComponent', speckles=0, sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    if w == h:
        shape(o, w, h, color, kind='Ellipse', order=order)
    else:
        shape(o, w, h, color, radius=min(w, h) / 2, order=order)
    return o


def colour_grip(name, cx, cy, order, parent):
    """The same on a field of colours, with the colour it is on in the middle."""
    o = grip(name + ' ring', cx, cy, 38, 38, order=order, parent=parent)
    shape(obj(name + ' dot', cx, cy, o), 22, 22, ACCENT, kind='Ellipse', order=order + 1)
    walls(name + ' dot walls', cx, cy, 22, 22, radius=11, order=order + 2, parent=o)
    return o


def text(name, x0, x1, cy, s, kind, size, color=TEXT, align='Left', order=10, parent=None, h=None,
         valign='Middle'):
    o = obj(name, (x0 + x1) / 2, cy, parent)
    o.add('Deki2D::TextComponent', text=s, font=font(kind, size), fontSize=size, width=m(x1 - x0),
          height=m(h or size * 1.5), color=color, align=align, verticalAlign=valign, pixelScale=1,
          sortingOrder=order, alphaMode='Blend', ignoreClip=False, decorationColor='#000000FF')
    return o


def sprite(name, cx, cy, art, w, h, tint='#FFFFFFFF', order=0, parent=None):
    o = obj(name, cx, cy, parent)
    o.add('Deki2D::SpriteComponent', sprite=sprite_guid(art), width=m(w), height=m(h), tintColor=tint,
          sortingOrder=order, renderMode='Normal', alphaMode='Blend', ignoreClip=False,
          flipHorizontal=False, flipVertical=False)
    # A picture is drawn as large as it is, whatever its width says: an icon's
    # size is its object's scale
    if art and art.startswith('icon_'):
        o.scale = round(w / ICON, 5)
    elif art and art.startswith('sky_'):
        o.scale = round(w / SKY, 5)
    return o


def backdrop(name, cx, cy, w, h, order, parent=None):
    """Behind a page, in the panel's colour."""
    o = obj(name, cx, cy, parent)
    # Filled from one column, not through a mask of the page's size
    # (src/common/PlainComponent.h). For what shows through it is no quicker
    o.add('PlainComponent', sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    shape(o, w, h, BG, order=order)
    return o


def outline(o, w, h, color, radius, line, order):
    """A line round something, in pieces (src/common/OutlineComponent.h)."""
    o.add('OutlineComponent', sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    return shape(o, w, h, color, radius=radius, line=line, order=order)


def shade_over(name, x0, y0, x1, y1, color, order, parent):
    """Over a page, under what opens on it: filled as a backdrop is, by a child with nothing under it."""
    o = obj(name, (x0 + x1) / 2, (y0 + y1) / 2, parent)
    dark = obj(name + ' dark', (x0 + x1) / 2, (y0 + y1) / 2, o)
    dark.add('PlainComponent', sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    shape(dark, x1 - x0, y1 - y0, color, order=order)
    return o


def collider(o, w, h):
    o.add('DekiInput::InputCollider', width=m(w), height=m(h), consumeInput=True, paddingBottom=0.0,
          paddingLeft=0.0, paddingRight=0.0, paddingTop=0.0)
    return o


def button(o, w, h):
    collider(o, w, h)
    o.add('Deki2D::ButtonComponent', inputCollider=o.id, isEnabled=True, state='Normal')
    return o


def switch(name, cx, cy, order=0):
    sw = obj(name, cx, cy)
    sw.add('Deki2D::SwitchComponent', isOn=True, isEnabled=True, width=m(56), height=m(32), onColor=ACCENT,
           offColor=TRACK, glideSpeed=14.0, inputCollider=sw.id)
    collider(sw, 64, 40)
    shape(obj('Track', cx, cy, sw), 56, 32, ACCENT, radius=100, order=order)
    walls('Walls', cx, cy, 56, 32, radius=16, order=order + 1, parent=sw)
    grip('Knob', cx, cy, 26, 26, order=order + 2, parent=sw)
    return sw


def key_icons(name, cx, cy, w, h, order, size, parent):
    """Shift, in its three states, and the key that takes a character away: over the
    keys the keyboard writes a letter on (TypeBox). Its third row of four starts
    and ends with those, each one and a half of ten wide."""
    side, y = 0.425 * w, cy + h / 8
    for art, tint in (('shift', TEXT), ('shift_on', ACCENT), ('shift_lock', ACCENT)):
        sprite('%s %s' % (name, art.replace('_', ' ')), cx - side, y, 'icon_' + art, size, size, tint=tint, order=order,
               parent=parent).active = False
    sprite(name + ' erase', cx + side, y, 'icon_erase', size, size, tint=TEXT, order=order, parent=parent)


def chip(name, x0, y0, x1, y1, label, color=CHIP, text_color=TEXT, order=0, size=13, kind='medium',
         parent=None):
    """A rounded button with a label in the middle."""
    b = rect(name, x0, y0, x1, y1, color, radius=min(18, (y1 - y0) / 2), order=order, parent=parent)
    button(b, x1 - x0, y1 - y0)
    text(name + ' text', x0, x1, (y0 + y1) / 2, label, kind, size, text_color, align='Center', parent=b,
         order=order + 2)
    return b


# Chips over the camera's view
SCRIM = '#0C1018C0'

# As many players can show their music at once (LiveFaces)
MUSIC_FACES = 4


def room_cover(page):
    """Over the card beside a room's tiles while the panel is changed: a pencil, and what there is to change."""
    x0, y0, x1, y1, o = 632, 84, RIGHT, 584, 8
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    card = rect('Edit card 0', x0, y0, x1, y1, POPUP, radius=20, order=o, parent=page)
    button(card, x1 - x0, y1 - y0)
    card.active = False
    dot = obj('Edit card 0 dot', cx, cy - 46, card)
    shape(dot, 52, 52, ACCENT, kind='Ellipse', order=o + 1)
    sprite('Edit card 0 icon', cx, cy - 46, 'icon_pencil', 26, 26, tint=DARK_TEXT, order=o + 2, parent=dot)
    text('Edit card 0 title', x0 + 16, x1 - 16, cy + 14, '', 'semibold', 20, align='Center', order=o + 1, parent=card)
    text('Edit card 0 note', x0 + 16, x1 - 16, cy + 42, 'Its picture, and what it shows', 'regular', 14,
         SOFT, align='Center', order=o + 1, parent=card)


def ticks(name, cx, cy, w, h, order, parent, dial=True):
    """Short strokes round a dial, or side by side like a sound (src/common/TicksComponent.h)."""
    o = obj(name, cx, cy, parent)
    o.add('TicksComponent', width=m(w), height=m(h), dial=dial, share=0.5, cool=False, sortingOrder=order,
          alphaMode='Blend', ignoreClip=False)
    return o


def remove_button(name, cx, cy, touch, order, parent):
    """Takes what it is beside off a list: a cross in a round hollow."""
    o = obj(name, cx, cy, parent)
    o.add('CeramicComponent', speckles=0, carved=True, sortingOrder=order, alphaMode='Blend', ignoreClip=False)
    shape(o, 32, 32, GROOVE, radius=16, order=order)
    button(o, touch, touch)
    sprite(name + ' icon', cx, cy, 'icon_close', 20, 20, tint=TEXT, order=order + 1, parent=o)


def home_cards(home):
    """What the large tiles of Home show and do (src/cards/HomeCards.h), which places the parts."""
    cx, cy = SW / 2, SH / 2

    face = obj('Time face', cx, cy, home)
    text('Time time', cx - 90, cx + 90, cy, '', 'semibold', 72, order=1, parent=face, h=100)
    text('Time date', cx - 90, cx + 90, cy, '', 'medium', 16, DIM, order=1, parent=face)
    sprite('Time sky', cx, cy, 'icon_cloud', 40, 40, tint=DIM, order=1, parent=face)
    text('Time degrees', cx - 40, cx + 40, cy, '', 'semibold', 34, order=1, parent=face, h=46)

    face = obj('Todo face', cx, cy, home)
    for i in range(4):
        name = 'Todo row %d ' % i
        box = obj(name + 'box', cx, cy, face)
        # Pressed in while there is something to do, and full once it is done
        box.add('CeramicComponent', speckles=0, carved=True, sortingOrder=1, alphaMode='Blend', ignoreClip=False)
        shape(box, 34, 34, GROOVE, radius=9, order=1)
        button(box, 56, 56)
        on = obj(name + 'on', cx, cy, box)
        on.add('CeramicComponent', speckles=0, sortingOrder=2, alphaMode='Blend', ignoreClip=False)
        shape(on, 34, 34, ACCENT, radius=9, order=2)
        sprite(name + 'check', cx, cy, 'icon_check', 22, 22, tint=DARK_TEXT, order=3, parent=on)
        on.active = False
        text(name + 'text', cx - 70, cx + 70, cy, '', 'medium', 19, order=1, parent=face)
        rect(name + 'strike', cx - 30, cy - 1, cx + 30, cy + 1, DIM, order=2, parent=face)
        remove_button(name + 'remove', cx, cy, 50, 1, face)
    text('Todo note', cx - 90, cx + 90, cy, '', 'regular', 15, DIM, align='Center', order=1, parent=face)

    face = obj('Quick face', cx, cy, home)
    for i in range(4):
        name = 'Quick button %d' % i
        b = obj(name, cx, cy, face)
        shape(b, 104, 132, CHIP, radius=16, order=0)
        button(b, 104, 132)
        sprite(name + ' icon', cx, cy - 20, 'icon_star', 38, 38, tint=ACCENT, order=1, parent=b)
        text(name + ' name', cx - 46, cx + 46, cy + 32, '', 'medium', 16, align='Center', order=1, parent=b)

    face = obj('Front face', cx, cy, home)
    b = obj('Front button', cx, cy, face)
    shape(b, 60, 60, ACCENT, radius=16, order=6)
    button(b, 76, 76)
    sprite('Front icon', cx, cy, 'icon_lock', 30, 30, tint=DARK_TEXT, order=1, parent=b)
    text('Front ask', cx - 90, cx + 90, cy, '', 'semibold', 16, WHITE, order=6, parent=face)

    for i in range(4):
        name = 'Dial %d ' % i
        face = obj(name + 'face', cx, cy, home)
        ticks(name + 'ticks', cx, cy, 172, 172, order=1, parent=face)
        text(name + 'target', cx - 80, cx + 80, cy, '', 'semibold', 38, align='Center', order=1, parent=face, h=54)
        sprite(name + 'thermo', cx, cy, 'icon_thermo', 20, 20, tint=DIM, order=1, parent=face)
        text(name + 'now', cx - 30, cx + 30, cy, '', 'medium', 15, DIM, order=1, parent=face)
        text(name + 'title', cx - 90, cx + 90, cy, '', 'semibold', 16, order=1, parent=face)
        for which, art, colour, tint in (('less', 'icon_minus', TRACK, TEXT), ('more', 'icon_plus', ACCENT, DARK_TEXT)):
            b = obj(name + which, cx, cy, face)
            shape(b, 86, 54, colour, radius=14, order=1)
            button(b, 86, 54)
            sprite(name + which + ' icon', cx, cy, art, 28, 28, tint=tint, order=2, parent=b)

    for i in range(6):
        name = 'Lamp %d ' % i
        face = obj(name + 'face', cx, cy, home)
        b = obj(name + 'badge', cx, cy, face)
        shape(b, 48, 48, TRACK, radius=14, order=1)
        button(b, 64, 64)
        sprite(name + 'icon', cx, cy, 'icon_bulb', 28, 28, tint=TEXT, order=2, parent=b)
        text(name + 'title', cx - 45, cx + 45, cy, '', 'semibold', 17, order=1, parent=face)
        text(name + 'says', cx - 90, cx + 90, cy, '', 'semibold', 44, align='Center', order=1, parent=face, h=60)
        # What fills the groove goes up to its walls, whose shade lies over it
        shape(obj(name + 'groove', cx, cy, face), 90, 238, GROOVE, radius=16, order=1, flat=True)
        walls(name + 'walls', cx, cy, 90, 238, radius=16, order=3, parent=face)
        sl = obj(name + 'slider', cx, cy, face)
        sl.add('Deki2D::SliderComponent', value=50.0, minValue=0.0, maxValue=100.0, step=1.0, keyStep=0.0,
               orientation='Vertical', width=m(90), height=m(238), knobSize=m(1), glideSpeed=0.0, inputCollider=sl.id)
        collider(sl, 90, 238)
        shape(obj('Track', cx, cy, sl), 90, 238, CLEAR, radius=16, order=1, flat=True)
        shape(obj('Fill', cx, cy, sl), 90, 119, ACCENT, radius=16, order=2, flat=True)
        shape(obj('Knob', cx, cy, sl), 1, 1, CLEAR, order=2, flat=True)
        # The colour lies deeper than the groove: its upper edge throws a shade on it
        walls('Brow', cx, cy, 90, 32, radius=16, order=3, parent=sl, brow=True)
        # To take hold of: it stands out of the groove
        grip('Handle', cx, cy, 56, 24, order=4, parent=sl)
        for k in range(3):
            dot = grip(name + 'colour %d' % k, cx, cy, 30, 30, order=2, parent=face, color=WHITE)
            button(dot, 50, 42)
            shape(obj(name + 'colour %d ring' % k, cx, cy, dot), 40, 40, TEXT[:7] + '00', kind='Ellipse', line=3.0,
                  order=1)


def faces(page):
    """What a large tile shows of a music player, of the energy today and of the power now.

    Each waits here until a tile has it (LiveFaces), which also puts its parts
    where that tile has room. Their orders are under those of a tile's pencil.
    """
    home = obj('Faces', SW / 2, SH / 2, page)
    home.active = False
    cx, cy = SW / 2, SH / 2
    for i in range(MUSIC_FACES):
        name = 'Music %d ' % i
        face = obj('Music face %d' % i, cx, cy, home)
        plain = rect(name + 'cover none', cx - 56, cy - 56, cx + 56, cy + 56, BADGE, radius=12, order=1,
                     parent=face)
        sprite(name + 'cover icon', cx, cy, 'icon_speaker', 44, 44, tint=DIM, order=2, parent=plain)
        sprite(name + 'cover own', cx, cy, None, 112, 112, order=2, parent=face).active = False
        text(name + 'title', cx - 90, cx + 90, cy, '', 'semibold', 20, order=1, parent=face)
        text(name + 'artist', cx - 90, cx + 90, cy, '', 'regular', 14, DIM, order=1, parent=face)
        text(name + 'speaker', cx - 90, cx + 90, cy, '', 'regular', 13, DIM, order=1, parent=face)
        ticks(name + 'wave', cx, cy, 190, 44, order=1, parent=face, dial=False)
        # All that works the player, hidden as one when there is none
        controls = obj(name + 'controls', cx, cy, face)
        for which, art in (('prev', 'icon_prev'), ('next', 'icon_next')):
            b = obj(name + which, cx, cy, controls)
            shape(b, 48, 48, TRACK, radius=14, order=1)
            button(b, 56, 60)
            sprite(name + which + ' icon', cx, cy, art, 26, 26, order=2, parent=b)
        play = obj(name + 'play', cx, cy, controls)
        shape(play, 66, 66, ACCENT, radius=16, order=1)
        button(play, 76, 76)
        sprite(name + 'play icon', cx + 1, cy, 'icon_play', 32, 32, tint=DARK_TEXT, order=2, parent=play).active = False
        sprite(name + 'pause icon', cx, cy, 'icon_pause', 32, 32, tint=DARK_TEXT, order=2, parent=play)

    home_cards(home)

    # The hours as bars, solar under grid
    face = obj('Energy face', cx, cy, home)
    text('Energy title', cx - 90, cx + 90, cy, 'Energy today', 'medium', 14, DIM, order=1, parent=face)
    text('Energy total', cx - 90, cx + 90, cy, '', 'semibold', 26, order=1, h=38, parent=face)
    text('Energy note', cx - 90, cx + 90, cy, '', 'regular', 12, DIM, order=1, parent=face)
    for name, colour in (('solar', AMBER), ('grid', ACCENT)):
        shape(obj('Energy %s dot' % name, cx, cy, face), 8, 8, colour, kind='Ellipse', order=1)
        text('Energy %s text' % name, cx - 50, cx + 50, cy, name.title(), 'regular', 12, order=1, parent=face)
    for h in range(24):
        rect('Energy solar %d' % h, cx - 3.5, cy - 1, cx + 3.5, cy + 1, AMBER[:7] + '00', radius=1.5, order=1, parent=face)
        rect('Energy grid %d' % h, cx - 3.5, cy - 1, cx + 3.5, cy + 1, GROOVE, radius=1.5, order=1, parent=face)
        if h % 6 == 0:
            text('Energy hour %d' % h, cx - 12, cx + 12, cy, '%02d' % h, 'regular', 11, DIM, align='Center', order=1,
                 parent=face)

    # The power the house draws now, and a line of it
    face = obj('Power face', cx, cy, home)
    text('Power label', cx - 90, cx + 90, cy, 'Power now', 'medium', 14, DIM, order=1, parent=face)
    text('Power', cx - 90, cx + 90, cy, '', 'semibold', 26, order=1, h=38, parent=face)
    chart = obj('Chart', cx, cy, face)
    chart.add('Deki2D::ChartComponent', kind='Line', points=[], pointCount=48, minValue=0.0, maxValue=1600.0,
              gridLines=0, lineWidth=m(2.0), width=m(240), height=m(56))
    shape(obj('Back', cx, cy, chart), 240, 56, '#12192500', radius=0, order=1)
    shape(obj('Grid', cx, cy, chart), 240, 56, TRACK, kind='Custom', order=1)
    shape(obj('Series', cx, cy, chart), 240, 56, ACCENT, kind='Custom', order=1)


# What a new panel shows, in place of the tiles and the menu (Welcome).
WELCOME = 2


def welcome_page():
    page = obj('Page welcome', SW / 2, PAGE_CY)
    page.active = False
    backdrop('Welcome backdrop', SW / 2, BACK_CY, SW, SH - HEADER + LAP, order=-20, parent=page)
    o = WELCOME
    GROUP[0] = page
    sprite('Welcome icon', 512, 142, 'icon_house', 48, 48, tint=ACCENT, order=o)
    text('Welcome title', 212, 812, 196, 'Welcome', 'semibold', 30, align='Center', order=o, h=44)
    text('Welcome about', 162, 862, 232, 'This panel shows and runs your home with Home Assistant. Two steps:',
         'regular', 16, DIM, align='Center', order=o)
    for s, (title, go) in enumerate((('Join your Wi-Fi', 'Choose Wi-Fi'), ('Sign in to Home Assistant', 'Connect'))):
        cy = 310 + 100 * s
        rect('Welcome step %d' % s, 172, cy - 43, 852, cy + 43, CHIP, radius=20, order=o)
        number = obj('Welcome number %d' % s, 222, cy)
        shape(number, 44, 44, TRACK, kind='Ellipse', order=o + 1)
        text('Welcome digit %d' % s, 200, 244, cy, str(s + 1), 'semibold', 20, align='Center', order=o + 2,
             parent=number)
        check = obj('Welcome check %d' % s, 222, cy)
        shape(check, 44, 44, GREEN, kind='Ellipse', order=o + 1)
        sprite('Welcome check icon %d' % s, 222, cy, 'icon_check', 24, 24, tint=DARK_TEXT, order=o + 2, parent=check)
        check.active = False
        text('Welcome name %d' % s, 264, 640, cy - 13, title, 'semibold', 20, order=o + 1)
        text('Welcome note %d' % s, 264, 640, cy + 14, '', 'regular', 14, DIM, order=o + 1)
        chip('Welcome go %d' % s, 668, cy - 26, 832, cy + 26, go, order=o + 1, size=16, kind='semibold')
    text('Welcome help', 162, 862, 506, 'No Home Assistant at home yet? It is free. Start at home-assistant.io',
         'regular', 14, DIM, align='Center', order=o)
    GROUP[0] = None


# The Wi-Fi page, over both: it comes up from below (SmartHome).
WIFI = 40


def wifi_page():
    page = obj('Page wifi', SW / 2, PAGE_CY)
    backdrop('Wifi backdrop', SW / 2, BACK_CY, SW, SH - HEADER + LAP, order=WIFI, parent=page)
    o = WIFI + 2
    GROUP[0] = page

    # The networks nearby, on the left.
    # The arrow back is where the settings have it
    back = rect('Wifi back', 32, 98, 80, 146, CHIP, radius=24, order=o)
    button(back, 56, 56)
    sprite('Wifi back icon', 55, 122, 'icon_back', 26, 26, tint=TEXT, order=o + 1, parent=back)
    text('Wifi title', 96, 300, 112, 'Wi-Fi', 'semibold', 22, order=o)
    text('Wifi status', 96, 500, 141, 'Not connected. Pick a network to join.', 'regular', 14, DIM, order=o)
    text('Wifi list title', 44, 240, 186, 'Networks nearby', 'medium', 13, DIM, order=o)
    text('Wifi searching', 300, 500, 186, '', 'regular', 12, DIM, align='Right', order=o)
    for i in range(6):
        y0 = 202 + 50 * i
        cy = y0 + 22
        row = rect('Wifi row %d' % i, 40, y0, 500, y0 + 44, CHIP, radius=12, order=o)
        button(row, 460, 44)
        row.active = False
        for b, art in ((1, 'icon_wifi_low'), (2, 'icon_wifi_mid'), (3, 'icon_wifi')):
            bars = sprite('Wifi row bars %d %d' % (b, i), 64, cy, art, 26, 26, order=o + 1, parent=row)
            bars.active = b == 3
        text('Wifi row name %d' % i, 88, 380, cy, 'Network', 'medium', 15, order=o + 1, parent=row)
        text('Wifi row state %d' % i, 380, 452, cy, '', 'regular', 12, GREEN, align='Right', order=o + 1,
             parent=row)
        sprite('Wifi row lock %d' % i, 474, cy, 'icon_lock', 16, 16, tint=DIM, order=o + 1, parent=row)
    chip('Wifi rescan', 40, 512, 180, 552, 'Search again', order=o)
    chip('Wifi forget', 190, 512, 340, 552, 'Forget network', order=o).active = False
    rect('Wifi divider', 519.5, 104, 520.5, 564, TRACK, order=o)

    # Nothing picked: without Wi-Fi how to join it, with it the way to a Home
    # Assistant of one's own (SetupPage). WiFiPage shows one of the two.
    hint = obj('Wifi hint side', 752, 342, page)
    offline = obj('Wifi offline hint', 752, 342, hint)
    sprite('Wifi offline icon', 752, 190, 'icon_wifi', 48, 48, tint=ACCENT, order=o, parent=offline)
    text('Wifi offline title', 560, 944, 242, 'Join your Wi-Fi', 'semibold', 22, align='Center', order=o,
         parent=offline)
    text('Wifi offline text', 560, 944, 276, 'Tap your network on the left and type its password.', 'regular', 14, DIM,
         align='Center', order=o, parent=offline)
    offer = obj('Wifi scan offer', 752, 390, offline)
    text('Wifi scan or', 560, 944, 330, 'or', 'regular', 14, DIM, align='Center', order=o, parent=offer)
    chip('Wifi scan', 632, 356, 872, 412, 'Scan it from your phone', ACCENT, DARK_TEXT, order=o, size=16,
         kind='semibold', parent=offer)
    text('Wifi scan why', 560, 944, 440, 'Nothing to type. The camera\'s pictures are never kept.', 'regular', 13, DIM,
         align='Center', order=o, parent=offer)
    online = obj('Wifi home hint', 752, 342, hint)
    online.active = False
    sprite('Home icon', 752, 206, 'icon_house', 48, 48, tint=ACCENT, order=o, parent=online)
    text('Home title', 560, 944, 258, 'Your home', 'semibold', 22, align='Center', order=o, parent=online)
    text('Home status', 560, 944, 296, '', 'regular', 14, DIM, align='Center', order=o, parent=online, h=44)
    chip('Home open', 632, 336, 872, 392, 'Connect your home', ACCENT, DARK_TEXT, order=o, size=16, kind='semibold',
         parent=online)
    text('Wifi hint text', 560, 944, 432, 'It works with Home Assistant, all set up on this screen.', 'regular', 13,
         DIM, align='Center', order=o, parent=online)

    # The password, typed on the screen's keyboard.
    side = obj('Wifi password side', 764, 342, page)
    side.active = False
    text('Wifi join title', 544, 984, 122, 'Password for', 'semibold', 18, order=o, parent=side)
    box = obj('Wifi password', 708, 168, side)
    box.add('Deki2D::TextareaComponent', inputCollider=box.id, text='', placeholder='Password', maxLength=64,
            oneLine=True, password=True, isEnabled=True, width=m(328), height=m(44))
    collider(box, 328, 44)
    carved('Box', 708, 168, 328, 44, CHIP, radius=10, order=o, parent=box)
    text('Text', 556, 860, 168, '', 'medium', 16, order=o + 1, parent=box)
    text('Placeholder', 556, 860, 168, 'Password', 'regular', 16, DIM, order=o + 1, parent=box)
    cursor = obj('Cursor', 560, 168, box)
    shape(cursor, 2, 22, ACCENT, order=o + 2)
    focus = obj('Focus', 708, 168, box)
    shape(focus, 328, 44, ACCENT[:7] + '00', radius=10, line=2.0, order=o + 2)
    chip('Wifi show', 888, 146, 984, 190, 'Show', order=o, parent=side)
    text('Wifi message', 544, 984, 208, '', 'regular', 13, AMBER, order=o, parent=side)
    keys = obj('Wifi keys', 764, 350, side)
    keys.add('Deki2D::KeyboardComponent', inputCollider=keys.id, target=box.id, mode='Lower', isEnabled=True,
             width=m(440), height=m(236))
    collider(keys, 440, 236)
    shape(obj('Caps', 764, 350, keys), 440, 236, TRACK, kind='Custom', order=o)
    shape(obj('Specials', 764, 350, keys), 440, 236, CHIP, kind='Custom', order=o)
    shape(obj('Light', 764, 350, keys), 440, 236, '#FFFFFFFF', kind='Custom', order=o, flat=True)
    shape(obj('Shade', 764, 350, keys), 440, 236, '#000000FF', kind='Custom', order=o, flat=True)
    shape(obj('Press', 764, 350, keys), 40, 50, ACCENT[:7] + 'AA', radius=6, order=o + 1)
    for k in range(31):
        text('Key%d' % k, 744, 784, 350, '', 'medium', 16, align='Center', order=o + 2, parent=keys)
    key_icons('Wifi keys', 764, 350, 440, 236, o + 3, 22, side)
    chip('Wifi cancel', 744, 500, 856, 548, 'Cancel', order=o, size=15, parent=side)
    chip('Wifi join', 868, 500, 984, 548, 'Join', ACCENT, DARK_TEXT, order=o, size=16, kind='semibold',
         parent=side)

    # The camera looks for the code a phone shows to share its network.
    scan = obj('Wifi scan side', 752, 342, page)
    scan.active = False
    text('Wifi scan note', 544, 960, 118, 'Hold your phone in front of the camera', 'semibold', 16, align='Center',
         order=o, parent=scan)
    rect('Wifi scan back', 600, 138, 904, 442, TRACK, radius=4, order=o, parent=scan)
    sprite('Wifi scan picture', 752, 290, '', 300, 300, order=o + 1, parent=scan)
    text('Wifi scan android', 544, 960, 464, 'Android: Wi-Fi settings, your network, Share', 'regular', 13, DIM,
         align='Center', order=o, parent=scan)
    text('Wifi scan iphone', 544, 960, 484, 'iPhone: Passwords app, Wi-Fi, your network, QR code', 'regular',
         13, DIM, align='Center', order=o, parent=scan)
    chip('Wifi scan cancel', 690, 506, 814, 550, 'Cancel', order=o, size=14, parent=scan)

    # Joining, and how it went.
    joining = obj('Wifi joining side', 752, 342, page)
    joining.active = False
    sprite('Wifi progress icon', 752, 262, 'icon_wifi', 48, 48, tint=ACCENT, order=o, parent=joining)
    text('Wifi progress', 560, 944, 316, 'Joining', 'semibold', 20, align='Center', order=o, parent=joining)
    text('Wifi progress detail', 560, 944, 346, '', 'regular', 14, DIM, align='Center', order=o, parent=joining)
    chip('Wifi try again', 690, 384, 814, 428, 'Try again', order=o, size=14, parent=joining).active = False

    GROUP[0] = None


# The setup page, over the Wi-Fi page (SetupPage). The header stays.
SETUP = 46
SETUP_ROW_GUID = det_guid('home-demo:setup-row')


def colours_part(o):
    """The panel's colours: one for the tiles and one for the buttons, and how
    it looks with them (ColourScreens)."""
    part = obj('Setup colours', 512, 368)
    part.active = False
    cards = obj('Colour cards', 336, 368, part)
    for r, (title, colours) in enumerate((('Tiles', TILE_COLOURS), ('Buttons', BUTTON_COLOURS))):
        y0 = 164 + 206 * r
        card = rect('Colour card %d' % r, 36, y0, 636, y0 + 194, CHIP, radius=16, order=o, parent=cards)
        text('Colour title %d' % r, 58, 400, y0 + 28, title, 'semibold', 20, order=o + 1, parent=card)
        for i in range(7):
            cx, cy = 94 + 81 * i, y0 + 115
            if i < 6:
                b = obj('Colour %d %d' % (r, i), cx, cy, card)
                b.add('CeramicComponent', speckles=i + 1, sortingOrder=o + 1, alphaMode='Blend', ignoreClip=False)
                shape(b, 66, 112, colours[i], radius=14, order=o + 1)
                sprite('Colour %d %d tick' % (r, i), cx, cy, 'icon_check', 34, 34, tint='#FFFFFFFF', order=o + 3,
                       parent=b).active = False
            else:
                b = obj('Colour %d %d' % (r, i), cx, cy, card)
                shape(b, 66, 112, '#808080FF', radius=14, order=o + 1)
                sprite('Colour %d own picture' % r, cx, cy, 'rainbow', 66, 112, order=o + 2, parent=b)
                sprite('Colour %d own pencil' % r, cx, cy, 'icon_pencil', 28, 28, tint='#FFFFFFFF', order=o + 3, parent=b)
            button(b, 80, 128)
            ring = obj('Colour %d %d ring' % (r, i), cx, cy, b)
            shape(ring, 78, 124, TEXT, radius=20, line=4.0, order=o + 3)
            ring.active = False
    # In the place of both: all colours, to find one's own
    own = obj('Colour own', 336, 368, part)
    own.active = False
    collider(own, 600, 408)
    sprite('Colour own field', 336, 368, None, 600, 408, order=o, parent=own)
    ring = colour_grip('Colour own', 336, 368, o + 2, own)

    # How it looks: two tiles, one that is on, and the heating
    look = obj('Colour look', 822, 368, part)
    for i, (icon, name) in enumerate((('icon_bulb', 'Kitchen'), ('icon_blinds', 'Blinds'))):
        x0, on = 656 + 172 * i, i == 0
        tile = rect('Colour look %d' % i, x0, 164, x0 + 160, 290, ACCENT if on else CHIP, radius=16, order=o, parent=look)
        sprite('Colour look icon %d' % i, x0 + 36, 200, icon, 34, 34, tint=DARK_TEXT if on else DIM, order=o + 1,
               parent=tile)
        text('Colour look name %d' % i, x0 + 20, x0 + 150, 262, name, 'semibold', 18, DARK_TEXT if on else DIM,
             order=o + 1, parent=tile)
        if on:
            carved('Colour look level', x0 + 134, 210, 16, 56, GROOVE, radius=8, order=o + 1, parent=tile)
            rect('Colour look level now', x0 + 126, 204, x0 + 142, 238, DARK_TEXT, radius=8, order=o + 2, parent=tile)
            walls('Colour look level walls', x0 + 134, 210, 16, 56, radius=8, order=o + 3, parent=tile)
        else:
            carved('Colour look level off', x0 + 134, 210, 16, 56, radius=8, order=o + 1, parent=tile)
    card = rect('Colour look heating', 656, 302, 988, 564, CHIP, radius=16, order=o, parent=look)
    for name, a1, colour, step in (('all', -45, GROOVE, 1), ('now', 60, ACCENT, 2)):
        angles = dict(kind='Arc', startAngle=math.radians(a1), endAngle=math.radians(225), roundCaps=True)
        if name == 'all':
            carved('Colour look dial ' + name, 822, 408, 180, 180, colour, order=o + step, parent=card, line=24.0, **angles)
        else:
            shape(obj('Colour look dial ' + name, 822, 408, card), 180, 180, colour, line=24.0, order=o + step, **angles)
    text('Colour look degrees', 740, 904, 406, '21.5°', 'semibold', 38, align='Center', order=o + 3, parent=card, h=54)
    for i, art in enumerate(('icon_minus', 'icon_plus')):
        b = rect('Colour look button %d' % i, 676 + 150 * i, 496, 818 + 150 * i, 548, (TRACK, ACCENT)[i], radius=12,
                 order=o + 1, parent=card)
        sprite('Colour look sign %d' % i, 747 + 150 * i, 522, art, 26, 26, tint=(TEXT, DARK_TEXT)[i], order=o + 2,
               parent=b)


def setup_page():
    page = obj('Page setup', SW / 2, PAGE_CY)
    backdrop('Setup backdrop', SW / 2, BACK_CY, SW, SH - HEADER + LAP, order=SETUP, parent=page)
    o = SETUP + 2
    GROUP[0] = page
    back = rect('Setup back', 32, 98, 80, 146, CHIP, radius=24, order=o)
    button(back, 56, 56)
    sprite('Setup back icon', 55, 122, 'icon_back', 26, 26, tint=TEXT, order=o + 1, parent=back)
    text('Setup title', 96, 620, 112, 'Connect your home', 'semibold', 22, order=o)
    # Room for two lines: what went wrong can be long
    text('Setup note', 96, 620, 150, '', 'regular', 14, DIM, order=o, h=38, valign='Top')
    chip('Setup action 0', 824, 100, 984, 144, 'Done', ACCENT, DARK_TEXT, order=o, size=15, kind='semibold')
    chip('Setup action 1', 652, 100, 812, 144, 'Cancel', order=o, size=15)
    # Left of "Done" over a list of devices: a field to search it, and a
    # cross that clears what was searched for (SetupSearch)
    bar = carved('Setup search', 602, 122, 324, 44, CHIP, radius=18, order=o)
    button(bar, 324, 44)
    bar.active = False
    sprite('Setup search icon', 466, 122, 'icon_search', 22, 22, tint=DIM, order=o + 1, parent=bar)
    text('Setup search text', 488, 752, 122, 'Search devices', 'regular', 15, DIM, order=o + 2, parent=bar)
    clear = rect('Setup search clear', 770, 100, 814, 144, CHIP, radius=18, order=o)
    button(clear, 44, 44)
    clear.active = False
    sprite('Setup search clear icon', 792, 122, 'icon_close', 22, 22, tint=DIM, order=o + 1, parent=clear)

    # A list of rows, each a setup-row.scene (SetupList)
    part = obj('Setup list', 512, 368, page)
    scroll = obj('Setup scroll', 512, 368, part)
    scroll.add('DekiInput::InputCollider', width=m(944), height=m(408), consumeInput=False, paddingBottom=0.0,
               paddingLeft=0.0, paddingRight=0.0, paddingTop=0.0)
    scroll.add('Deki2D::ScrollComponent', inputCollider=scroll.id, mode='Template', itemScene=SETUP_ROW_GUID,
               direction='Vertical', itemSpacing=m(6), paddingTop=0.0, paddingBottom=m(16), paddingLeft=0.0,
               paddingRight=0.0, deceleration=0.95, bounceStiffness=0.15, enableBounce=True, enableInertia=True,
               reverseDrag=False)
    window = obj('Clip', 512, 368, scroll)
    window.add('Deki2D::ClipComponent', width=m(944), height=m(408), sortingOrder=o)
    row = obj('Template', 512, 368, window)
    row.add('Deki2D::ScrollElement', width=m(944), height=m(56))

    # Waiting for something
    wait = obj('Setup message', 512, 340, page)
    wait.active = False
    sprite('Setup message icon', 512, 340, 'icon_house', 48, 48, tint=DIM, order=o, parent=wait)

    # A question before something that can't be undone, over all the rest
    # (SetupScreens::Confirm). The shade takes the taps, and one there is no.
    # The card is in it, not beside it: both would have a tap on the card
    ask = obj('Setup ask', SW / 2, SH / 2, page)
    ask.active = False
    shade = shade_over('Setup ask shade', 0, 0, SW, SH, '#05080DD0', order=SETUP + 14, parent=ask)
    button(shade, SW, SH)
    card = rect('Setup ask card', 222, 164, 802, 436, POPUP, radius=24, order=SETUP + 15, parent=shade)
    collider(card, 580, 272)
    text('Setup ask title', 254, 770, 204, '', 'semibold', 24, order=SETUP + 16, parent=card)
    text('Setup ask text', 254, 770, 286, '', 'regular', 16, SOFT, order=SETUP + 16, parent=card, h=112,
         valign='Top')
    chip('Setup ask no', 254, 360, 504, 412, 'Cancel', order=SETUP + 16, size=16, parent=card)
    chip('Setup ask yes', 520, 360, 770, 412, '', AMBER, DARK_TEXT, order=SETUP + 16, size=16, kind='semibold',
         parent=card)

    # The icons a page can have, as IconArt counts them; the last ones are not among them
    part = obj('Setup icons', 512, 368, page)
    part.active = False
    for i, art in enumerate(ICON_ART[:36]):
        cx, cy = 92 + 105 * (i % 9), 212 + 100 * (i // 9)
        b = rect('Setup icon %d' % i, cx - 47, cy - 44, cx + 47, cy + 44, CHIP, radius=16, order=o, parent=part)
        button(b, 100, 94)
        sprite('Setup icon art %d' % i, cx, cy, 'icon_' + art, 32, 32, tint=TEXT, order=o + 1, parent=b)

    # The pictures for while nobody uses the panel
    part = obj('Setup pictures', 512, 368, page)
    part.active = False
    for i in range(12):
        cx, cy = 152 + 240 * (i % 4), 232 + 138 * (i // 4)
        b = rect('Setup picture %d' % i, cx - 112, cy - 63, cx + 112, cy + 63, CHIP, radius=0, order=o, parent=part)
        button(b, 236, 134)
        text('Setup picture name %d' % i, cx - 104, cx + 104, cy, '', 'regular', 12, DIM, align='Center', order=o + 1,
             parent=b)
        sprite('Setup picture art %d' % i, cx, cy, None, 224, 126, order=o + 2, parent=b)
        dot = obj('Setup picture tick %d' % i, cx + 92, cy - 43, b)
        shape(dot, 28, 28, ACCENT, kind='Ellipse', order=o + 3)
        sprite('Setup picture check %d' % i, cx + 92, cy - 43, 'icon_check', 18, 18, tint=DARK_TEXT, order=o + 4,
               parent=dot)

    colours_part(o)

    # The code of a lock, on large numbers (SetupCode)
    part = obj('Setup pad', 512, 368, page)
    part.active = False
    carved('Setup pad box', 512, 202, 344, 52, CHIP, radius=12, order=o, parent=part)
    for i in range(12):
        dot = obj('Setup pad dot %d' % i, 512, 202, part)
        shape(dot, 12, 12, ACCENT, kind='Ellipse', order=o + 1)
        dot.active = False
    for k in range(12):
        # 1 to 9, then delete, 0 and OK
        key = k + 1 if k < 9 else (10, 0, 11)[k - 9]
        cx, cy = 396 + 116 * (k % 3), 280 + 78 * (k // 3)
        b = rect('Setup pad %d' % key, cx - 54, cy - 35, cx + 54, cy + 35, ACCENT if key == 11 else CHIP, radius=16,
                 order=o, parent=part)
        button(b, 114, 76)
        if key == 10:
            sprite('Setup pad delete', cx, cy, 'icon_back', 27, 27, tint=TEXT, order=o + 1, parent=b)
        else:
            text('Setup pad text %d' % key, cx - 50, cx + 50, cy, 'OK' if key == 11 else str(key),
                 'semibold' if key == 11 else 'medium', 22, DARK_TEXT if key == 11 else TEXT, align='Center',
                 order=o + 1, parent=b)

    # Signing in with a phone (SetupPhone)
    part = obj('Setup phone', 512, 368, page)
    part.active = False
    # The white of a 16-bit picture, as the code on it is
    rect('Setup phone card', 88, 190, 412, 514, '#F8FCF8FF', radius=16, order=o, parent=part)
    sprite('Setup phone code', 250, 352, None, 300, 300, order=o + 1, parent=part)
    for i, line in enumerate(("Point your phone's camera at the code", 'Sign in to Home Assistant on your phone',
                              'Come back here: the panel is connected')):
        # The first one has a line below it
        cy = (212, 290, 342)[i]
        dot = obj('Setup phone step %d' % i, 488, cy, part)
        shape(dot, 36, 36, CHIP, kind='Ellipse', order=o)
        text('Setup phone number %d' % i, 470, 506, cy, str(i + 1), 'semibold', 16, ACCENT, align='Center',
             order=o + 1, parent=dot)
        text('Setup phone line %d' % i, 522, 984, cy, line, 'medium', 17, order=o, parent=part)
    text('Setup phone address', 522, 984, 240, '', 'regular', 15, ACCENT, order=o, parent=part)
    text('Setup phone why', 470, 984, 394, 'Your phone must be on the same Wi-Fi. Your password stays on it.',
         'regular', 14, DIM, order=o, parent=part)
    text('Setup phone who', 470, 984, 418, '', 'regular', 14, DIM, order=o, parent=part)
    chip('Setup phone type', 470, 456, 730, 512, 'Type it here instead', order=o, size=16, parent=part)

    # Typing, on the screen's keyboard
    part = obj('Setup typing', 512, 368, page)
    part.active = False
    box = obj('Setup text', 372, 194, part)
    box.add('Deki2D::TextareaComponent', inputCollider=box.id, text='', placeholder='Name', maxLength=64,
            oneLine=True, password=False, isEnabled=True, width=m(664), height=m(52))
    collider(box, 664, 52)
    carved('Box', 372, 194, 664, 52, CHIP, radius=12, order=o, parent=box)
    text('Text', 56, 688, 194, '', 'medium', 18, order=o + 1, parent=box)
    text('Placeholder', 56, 688, 194, 'Name', 'regular', 18, DIM, order=o + 1, parent=box)
    shape(obj('Cursor', 60, 194, box), 2, 26, ACCENT, order=o + 2)
    shape(obj('Focus', 372, 194, box), 664, 52, ACCENT[:7] + '00', radius=12, line=2.0, order=o + 2)
    chip('Setup show', 716, 168, 812, 220, 'Show', order=o, size=15, parent=part)
    chip('Setup next', 824, 168, 984, 220, 'Next', ACCENT, DARK_TEXT, order=o, size=17, kind='semibold', parent=part)
    keys = obj('Setup keys', 512, 403, part)
    keys.add('Deki2D::KeyboardComponent', inputCollider=keys.id, target=box.id, mode='Lower', isEnabled=True,
             width=m(944), height=m(338))
    collider(keys, 944, 338)
    shape(obj('Caps', 512, 403, keys), 944, 338, TRACK, kind='Custom', order=o)
    shape(obj('Specials', 512, 403, keys), 944, 338, CHIP, kind='Custom', order=o)
    shape(obj('Light', 512, 403, keys), 944, 338, '#FFFFFFFF', kind='Custom', order=o, flat=True)
    shape(obj('Shade', 512, 403, keys), 944, 338, '#000000FF', kind='Custom', order=o, flat=True)
    shape(obj('Press', 512, 403, keys), 88, 76, ACCENT[:7] + 'AA', radius=10, order=o + 1)
    for k in range(31):
        text('Key%d' % k, 472, 552, 403, '', 'medium', 22, align='Center', order=o + 2, parent=keys)
    key_icons('Setup keys', 512, 403, 944, 338, o + 3, 30, part)
    GROUP[0] = None


def setup_row():
    """A row of the setup's lists, which SetupList fills."""
    top, ids = list(TOP), _next_id[0]
    TOP.clear()
    _next_id[0] = 0
    cx, cy, o = SW / 2, SH / 2, SETUP + 2
    row = obj('Setup row', cx, cy)
    row.add('Deki2D::ScrollElement', width=m(944), height=m(56))
    body = obj('Row body', cx, cy, row)
    face = rect('Face', cx - 472, cy - 28, cx + 472, cy + 28, CHIP, radius=14, order=o, parent=body)
    button(face, 944, 56)
    sprite('Icon', cx - 442, cy, 'icon_star', 27, 27, tint=DIM, order=o + 1, parent=face)
    text('Name', cx - 420, cx + 100, cy, '', 'medium', 16, order=o + 1, parent=face)
    text('Note', cx - 420, cx + 100, cy + 12, '', 'regular', 12, DIM, order=o + 1, parent=face)
    text('Value', cx + 112, cx + 412, cy, '', 'regular', 14, DIM, align='Right', order=o + 1, parent=face)
    sprite('Open', cx + 448, cy, 'icon_chevron', 20, 20, tint=DIM, order=o + 1, parent=face)
    tick = obj('Tick', cx + 444, cy, face)
    shape(tick, 28, 28, TRACK, kind='Ellipse', order=o + 1)
    sprite('Mark', cx + 444, cy, 'icon_check', 18, 18, tint=DARK_TEXT, order=o + 2, parent=tick)
    for name, art, x in (('Up', 'icon_up', 342), ('Down', 'icon_down', 394), ('Remove', 'icon_close', 446)):
        b = obj(name, cx + x, cy, face)
        shape(b, 40, 40, TRACK, kind='Ellipse', order=o + 1)
        button(b, 52, 56)
        sprite(name + ' icon', cx + x, cy, art, 20, 20, order=o + 2, parent=b)
    scene = {'formatVersion': 1, 'objects': [row.json()]}
    TOP[:] = top
    _next_id[0] = ids
    return scene


def inspector(panel):
    """Beside the tiles: all there is to set on the picked one. The code shows the
    parts the device has and puts them one under the other (Inspector), each on
    a card of its own with room around what is in it."""
    o = 10
    x0, x1, cx = 656, 980, 818
    group('Group inspector', cx, 334, panel)
    text('Insp name', x0, 912, 112, '', 'semibold', 20, order=o)
    text('Insp info', x0, 912, 138, '', 'regular', 14, DIM, order=o)
    switch('Insp switch', 952, 124, order=o)
    cross = obj('Insp close', 960, 124)
    # Over the veil: it can always be closed
    shape(cross, 40, 40, CHIP, kind='Ellipse', order=o + 8)
    button(cross, 56, 56)
    sprite('Insp close icon', 960, 124, 'icon_close', 20, 20, tint=TEXT, order=o + 9, parent=cross)
    rect('Insp veil', 632, 84, RIGHT, 584, BG[:7] + '80', radius=16, order=o + 7).active = False
    text('Insp note', x0, x1, 300, '', 'regular', 15, DIM, align='Center', order=o).active = False

    part = obj('Insp picture part', cx, 301)
    rect('Insp picture back', x0, 176, x1, 368, CHIP, radius=16, order=o, parent=part)
    text('Insp picture note', x0, x1, 272, '', 'regular', 13, DIM, align='Center', order=o + 1, parent=part)
    sprite('Insp picture', cx, 272, None, 324, 192, order=o + 2, parent=part).active = False
    chip('Insp large', x0, 378, x1, 426, 'Full screen', order=o, size=15, parent=part)

    # Filled by OpeningView
    part = rect('Insp opening part', x0, 176, x1, 366, CHIP, radius=18, order=o)
    sprite('Insp opening wall', cx, 271, None, 324, 190, order=o + 1, parent=part)
    sprite('Insp opening moving', cx, 271, None, 324, 190, order=o + 2, parent=part)

    part = obj('Insp value part', cx, 232)
    rect('Insp value back', x0, 176, x1, 288, CHIP, radius=18, order=o, parent=part)
    text('Insp value', x0 + 16, x1 - 16, 220, '', 'semibold', 30, align='Center', order=o + 1, parent=part, h=44)
    text('Insp under', x0 + 16, x1 - 16, 256, '', 'regular', 14, DIM, align='Center', order=o + 1, parent=part)

    part = obj('Insp dial part', cx, 270)
    rect('Insp dial back', x0, 176, x1, 364, CHIP, radius=18, order=o, parent=part)
    dial = obj('Dial', cx, 282, part)
    dial.add('Deki2D::ArcComponent', value=21.5, minValue=15.0, maxValue=28.0, step=0.5, size=m(178),
             thickness=m(22), startAngle=3.9269908, sweepAngle=4.712389, interactive=True, inputCollider=dial.id)
    collider(dial, 178, 178)
    shape(obj('Track', cx, 282, dial), 178, 178, GROOVE, kind='Arc', line=22, roundCaps=True, order=o + 1)
    shape(obj('Indicator', cx, 282, dial), 178, 178, ACCENT, kind='Arc', line=22, roundCaps=True, order=o + 2)
    walls('Insp dial walls', cx, 282, 178, 178, order=o + 3, parent=dial, kind='Arc', line=22,
          startAngle=math.radians(-45), endAngle=math.radians(225), roundCaps=True)
    grip('Knob', cx, 282, 34, 34, order=o + 4, parent=dial)
    text('Target', cx - 60, cx + 60, 274, '', 'semibold', 34, align='Center', order=o + 2, parent=part, h=48)
    text('Climate status', cx - 60, cx + 60, 310, '', 'regular', 14, DIM, align='Center', order=o + 2, parent=part)
    for name, art, bx in (('Cooler', 'icon_minus', 696), ('Warmer', 'icon_plus', 940)):
        b = obj(name, bx, 282, part)
        shape(b, 52, 52, TRACK, kind='Ellipse', order=o + 1)
        button(b, 72, 80)
        sprite(name + ' icon', bx, 282, art, 24, 24, tint=TEXT, order=o + 2, parent=b)

    # The picked one of several is a pill with room around it
    part = obj('Insp modes', cx, 400)
    carved('Insp modes back', cx, 400, x1 - x0, 52, radius=18, order=o, parent=part)
    for i in range(4):
        mx = x0 + 5 + 78.5 * i
        b = rect('Insp mode %d' % i, mx + 1, 379, mx + 77.5, 421, CLEAR, radius=13, order=o + 1, parent=part)
        button(b, 78.5, 52)
        text('Insp mode %d text' % i, mx, mx + 78.5, 400, '', 'medium', 14, DIM, align='Center', order=o + 2, parent=b)

    part = obj('Insp acts', cx, 300)
    for i in range(3):
        ax = cx + 111 * (i - 1)
        b = rect('Insp act %d' % i, ax - 51, 258, ax + 51, 342, CHIP, radius=18, order=o, parent=part)
        button(b, 102, 84)
        sprite('Insp act %d icon' % i, ax, 287, 'icon_play', 26, 26, tint=TEXT, order=o + 1, parent=b)
        text('Insp act %d text' % i, ax - 48, ax + 48, 320, '', 'medium', 14, DIM, align='Center', order=o + 1, parent=b)

    go = rect('Insp go', x0, 272, x1, 328, ACCENT, radius=18, order=o)
    button(go, x1 - x0, 60)
    sprite('Insp go icon', x0 + 34, 300, 'icon_lock', 24, 24, tint=DARK_TEXT, order=o + 1, parent=go)
    text('Insp go text', x0 + 56, x1 - 56, 300, '', 'semibold', 17, DARK_TEXT, align='Center', order=o + 1, parent=go)

    # A thick bar the knob stays inside of. The slider's own parts run between
    # the middles of the bar's round ends; the knob is the round end of the
    # filled part, with a white dot on it
    for i in range(2):
        top = 290 + 110 * i
        cy, by = top + 49, top + 64
        bx0, bx1 = x0 + 16, x1 - 16
        part = obj('Insp bar %d' % i, cx, cy)
        rect('Insp bar back %d' % i, x0, top, x1, top + 98, CHIP, radius=18, order=o, parent=part)
        text('Insp bar label %d' % i, x0 + 18, 850, top + 25, '', 'medium', 14, DIM, order=o + 1, parent=part)
        text('Insp bar value %d' % i, 860, x1 - 18, top + 25, '', 'medium', 15, align='Right', order=o + 1, parent=part)
        shape(obj('Insp bar groove %d' % i, (bx0 + bx1) / 2, by, part), bx1 - bx0 + 10, 46, GROOVE, radius=23, order=o + 1,
              flat=True)
        walls('Insp bar walls %d' % i, (bx0 + bx1) / 2, by, bx1 - bx0 + 10, 46, radius=23, order=o + 5, parent=part)
        shape(obj('Insp bar end %d' % i, bx0 + 18, by, part), 46, 46, ACCENT, kind='Ellipse', order=o + 2, flat=True)
        sl = obj('Insp slider %d' % i, cx, by, part)
        wide = bx1 - bx0 - 36
        sl.add('Deki2D::SliderComponent', value=80.0, minValue=0.0, maxValue=100.0, step=1.0, keyStep=0.0,
               orientation='Horizontal', width=m(wide), height=m(46), knobSize=m(46), glideSpeed=0.0,
               inputCollider=sl.id)
        collider(sl, x1 - x0, 56)
        shape(obj('Track', cx, by, sl), wide, 46, CLEAR, order=o + 1)
        shape(obj('Fill', cx, by, sl), wide, 46, ACCENT, order=o + 2, flat=True)
        # Where a blind goes, while it is on its way: the knob passes over it
        shape(obj('Insp bar mark %d' % i, cx, by, sl), 5, 22, WHITE, radius=2.5, order=o + 3)
        knob = obj('Knob', cx, by, sl)
        shape(knob, 46, 46, ACCENT, kind='Ellipse', order=o + 4, flat=True)
        grip('Insp bar dot %d' % i, cx, by, 34, 34, order=o + 6, parent=knob)

    part = obj('Insp tones', cx, 500)
    carved('Insp tones back', cx, 500, x1 - x0, 52, radius=18, order=o, parent=part)
    for t, label in enumerate(('Warm', 'Neutral', 'Cool')):
        tx = x0 + 5 + 105 * t
        b = rect('Insp tone %d' % t, tx + 1, 479, tx + 103, 521, CLEAR, radius=13, order=o + 1, parent=part)
        button(b, 105, 52)
        text('Insp tone %d text' % t, tx, tx + 104, 500, label, 'medium', 14, DIM, align='Center', order=o + 2, parent=b)

    # Rows of a list: a calendar's events, a to-do list, music, or more to pick
    # from than fit in a row. The code puts them under each other in the room
    # the rest leaves, and turns the pages
    part = obj('Insp list', cx, 400)
    for i in range(7):
        b = rect('Insp row %d' % i, x0, 378, x1, 422, CHIP, radius=12, order=o, parent=part)
        button(b, x1 - x0, 50)
        text('Insp row %d text' % i, x0 + 14, x1 - 112, 400, '', 'medium', 15, order=o + 1, parent=b)
        text('Insp row %d side' % i, x1 - 122, x1 - 38, 400, '', 'regular', 13, DIM, align='Right', order=o + 1,
             parent=b)
        sprite('Insp row %d icon' % i, x1 - 20, 400, 'icon_check', 18, 18, tint=ACCENT, order=o + 1, parent=b)
        remove_button('Insp row %d remove' % i, x1 - 24, 400, 48, o + 1, b)
    pager = obj('Insp pager', cx, 400, part)
    for name, art, bx in (('Insp page back', 'icon_back', x0 + 22), ('Insp page next', 'icon_forward', x1 - 22)):
        b = obj(name, bx, 400, pager)
        shape(b, 36, 36, CHIP, kind='Ellipse', order=o)
        button(b, 64, 44)
        sprite(name + ' icon', bx, 400, art, 18, 18, tint=TEXT, order=o + 1, parent=b)
    text('Insp page', x0 + 50, x1 - 50, 400, '', 'regular', 13, DIM, align='Center', order=o, parent=pager)
    text('Insp list note', x0, x1, 400, '', 'regular', 15, DIM, align='Center', order=o, parent=part)

    # All colours to pick one from, drawn by the code (ColourField), and a ring
    # around the one the light shows
    part = obj('Insp colours', cx, 450)
    collider(part, x1 - x0, 158)
    sprite('Insp colours field', cx, 450, None, x1 - x0, 158, order=o, parent=part)
    colour_grip('Insp colours', cx, 450, o + 1, part)

    # The colours picked most: a dot each, ringed when the light shows it. The code
    # paints the dots (kSwatches)
    part = obj('Insp swatches', cx, 560)
    rect('Insp swatches back', x0, 534, x1, 586, CHIP, radius=18, order=o, parent=part)
    step = (x1 - x0 - 10) / 7.0
    for i in range(7):
        sx = x0 + 5 + step * (i + 0.5)
        dot = grip('Insp swatch %d' % i, sx, 560, 30, 30, order=o + 2, parent=part, color=WHITE)
        button(dot, step, 52)
        shape(obj('Insp swatch ring %d' % i, sx, 560, dot), 40, 40, TEXT[:7] + '00', kind='Ellipse', line=2.5,
              order=o + 1)
    GROUP[0] = None


# What the panel shows while nobody uses it, over everything (ArtScreen)
ART = 70
# And over that
WARNING = 80


def art_page():
    page = obj('Page art', SW / 2, SH / 2)
    page.active = False
    back = obj('Wall back', SW / 2, SH / 2, page)
    shape(back, SW, SH + PAST * 2, '#000000FF', order=ART)
    button(back, SW, SH + PAST * 2)
    edge = obj('Wall edge', SW / 2, SH / 2, page)
    shape(edge, 100, 100, '#00000000', order=ART + 1)
    sprite('Wall picture', SW / 2, SH / 2, None, SW, SH, order=ART + 2, parent=page)
    turned = sprite('Wall time haze', 210, SH - 60, 'haze', 420, 120, tint='#FFFFFF00', order=ART + 3, parent=page)
    turned.components[-1]['properties'].update(flipHorizontal=True, flipVertical=True)
    text('Wall time', 28, 228, 570, '', 'art', 18, TEXT, order=ART + 4, parent=page)
    sprite('Wall credit haze', SW - 210, 60, 'haze', 420, 120, tint='#FFFFFF00', order=ART + 3, parent=page)
    text('Wall credit', 600, 996, 30, '', 'art', 18, TEXT, align='Right', order=ART + 4, parent=page)
    # Under its lower edge, for when it lifts off the panel
    for side, x in (('left', SW / 2 - 270), ('right', SW / 2 + 270)):
        under = sprite('Wall shadow ' + side, x, SH + 21, 'fade_wide', 540, 42, tint='#00000070', order=ART + 2, parent=page)
        under.components[-1]['properties'].update(flipVertical=True)
        under.active = False
    veil = obj('Wall veil', SW / 2, SH / 2, page)
    shape(veil, SW, SH + PAST * 2, '#00000000', order=ART + 5)


ROW_GUID = det_guid('home-demo:room-row')
RAIL_ITEM_GUID = det_guid('home-demo:rail-item')
# The side menu: down to the gear at the foot of the screen, a button every
# RAIL_STEP pixels
RAIL_TOP = 8
RAIL_TALL = 504
RAIL_CY = RAIL_TOP + RAIL_TALL / 2
RAIL_STEP = 72


def rail_item():
    """A button of the side menu, with its pencil for when the panel is changed (Rail)."""
    top, ids = list(TOP), _next_id[0]
    TOP.clear()
    _next_id[0] = 0
    cx, cy = 48, SH / 2
    item = obj('Rail item', cx, cy)
    item.add('Deki2D::ScrollElement', width=m(92), height=m(RAIL_STEP))
    body = obj('Row body', cx, cy, item)
    face = obj('Face', cx, cy, body)
    shape(face, 56, 56, CLEAR, radius=16, order=1)
    button(face, 88, RAIL_STEP)
    sprite('Icon', cx, cy, 'icon_house', 30, 30, tint=DIM, order=2, parent=face)
    pencil = obj('Pencil', cx + 25, cy - 23, face)
    shape(pencil, 26, 26, ACCENT, kind='Ellipse', order=4)
    button(pencil, 40, 40)
    sprite('Pencil icon', cx + 25, cy - 23, 'icon_pencil', 15, 15, tint=DARK_TEXT, order=5, parent=pencil)
    pencil.active = False
    scene = {'formatVersion': 1, 'objects': [item.json()]}
    TOP[:] = top
    _next_id[0] = ids
    return scene


def board_tile(name, x, cy, order, parent=None):
    """One tile, which RoomBoard sizes and fills."""
    tile = rect(name, x - 92, cy - 80, x + 92, cy + 80, CHIP, radius=16, order=order, parent=parent)
    button(tile, 184, 160)
    # A camera's (LiveStills)
    sprite('Picture', x, cy, None, 184, 160, order=order + 1, parent=tile).active = False
    # How bright, or how far open
    level = obj('Level', x + 70, cy - 40, tile)
    shape(level, 16, 56, GROOVE, radius=8, order=order + 1)
    level.active = False
    shape(obj('Level now', x + 70, cy - 40, level), 16, 56, DIM, radius=8, order=1)
    walls('Level walls', x + 70, cy - 40, 16, 56, radius=8, order=2, parent=level)
    # On a camera's picture: it is of now
    live = obj('Live', x - 64, cy - 52, tile)
    shape(live, 11, 11, '#FF4B3EFF', kind='Ellipse', order=order + 2)
    live.active = False
    frame = obj('Frame', x, cy, tile)
    outline(frame, 184, 160, ACCENT, 16, 3.0, order + 3)
    frame.active = False
    badge = obj('Badge', x - 60, cy - 48, tile)
    # As a pencil it is over all else on the tile
    shape(badge, 48, 48, TRACK, radius=14, order=order + 8)
    button(badge, 64, 64)
    sprite('Icon', x - 60, cy - 48, 'icon_bulb', 28, 28, tint=TEXT, order=order + 2, parent=badge)
    # What is in a room, on the tile of that room
    for i in range(6):
        part = obj('Part %d' % i, x, cy, tile)
        shape(part, 60, 60, TRACK, radius=16, order=order + 1)
        button(part, 80, 92)
        sprite('Part icon', x, cy, 'icon_bulb', 30, 30, tint=DIM, order=order + 2, parent=part)
        text('Part name', x - 40, x + 40, cy + 45, '', 'medium', 13, DIM, align='Center', order=order + 2, parent=part)
        text('Part says', x - 40, x + 40, cy + 62, '', 'regular', 14, DIM, align='Center', order=order + 2, parent=part)
        part.active = False
    text('Corner', x - 34, x + 78, cy - 48, '', 'medium', 15, DIM, align='Right', order=order + 2, parent=tile)
    text('Name', x - 78, x + 80, cy + 42, 'Room', 'semibold', 17, order=order + 2, parent=tile)
    text('State', x - 78, x + 80, cy + 62, '', 'regular', 13, DIM, order=order + 2, parent=tile)
    # Its corner, to make it larger and smaller, while the page is changed
    sprite('Grip', x + 76, cy + 64, 'icon_grip', 24, 24, tint=TEXT, order=order + 8, parent=tile).active = False
    return tile


def room_row():
    """A row of tiles: eight, which RoomBoard sizes and fills, or hides."""
    top, ids = list(TOP), _next_id[0]
    TOP.clear()
    _next_id[0] = 0
    cx, cy = SW / 2, SH / 2
    row = obj('Room row', cx, cy)
    row.add('Deki2D::ScrollElement', width=m(520), height=m(160))
    body = obj('Row body', cx, cy, row)
    for i in range(8):
        x = cx + 194 * (i % 4 - 1.5)
        board_tile('Tile %d' % i, x, cy, 3, body)
    scene = {'formatVersion': 1, 'objects': [row.json()]}
    TOP[:] = top
    _next_id[0] = ids
    return scene


# ---------------------------------------------------------------------------

# As in icons.py
SKIES = ('sun', 'moon', 'cloud_sun', 'cloud', 'rain', 'snow', 'bolt', 'wind')


def weather_page():
    """The weather now, the next hours and the next days, over the page. A tap beside the card closes it."""
    page = obj('Weather page', SW / 2, SH / 2)
    page.active = False
    shade = shade_over('Weather shade', 0, 0, SW, SH, '#05080DC0', order=40, parent=page)
    button(shade, SW, SH)
    x0, x1 = 142, 882
    card = rect('Weather card', x0, 84, x1, 584, POPUP, radius=24, order=41, parent=shade)
    collider(card, x1 - x0, 500)
    left, right = x0 + 24, x1 - 24
    back = rect('Weather back', left - 4, 100, left + 40, 144, CHIP, radius=22, order=42, parent=card)
    button(back, 56, 56)
    sprite('Weather back icon', left + 17, 122, 'icon_back', 24, 24, tint=TEXT, order=43, parent=back)
    text('Weather title', left + 54, 600, 122, 'Weather', 'semibold', 22, order=42, parent=card)

    # The weather itself, behind what is written (src/screen/WeatherShow.h)
    middle = (x0 + x1) / 2
    for i in range(3):
        sprite('Weather drift %d' % i, middle, 160, 'large_cloud', 78, 78, tint='#FFFFFF00', order=42, parent=card)
    for i in range(16):
        shape(obj('Weather grain %d' % i, middle, 160, card), 4, 4, '#FFFFFF00', radius=100, order=42)
    sprite('Weather now icon', left + 28, 192, 'sky_cloud', 48, 48, tint=TEXT, order=46, parent=card)
    skies = obj('Weather skies', middle, 192, card)
    skies.active = False
    for name in SKIES:
        sprite('Sky ' + name, middle, 192, 'sky_' + name, 48, 48, parent=skies)
    text('Weather now', left + 66, left + 190, 192, '', 'semibold', 46, order=42, parent=card, h=60)
    text('Weather now sky', left + 194, 600, 181, '', 'medium', 19, order=42, parent=card)
    text('Weather now range', left + 194, 600, 206, '', 'regular', 15, SOFT, order=42, parent=card)
    text('Weather now damp', 610, right, 181, '', 'regular', 15, SOFT, align='Right', order=42, parent=card)
    text('Weather now wind', 610, right, 206, '', 'regular', 15, SOFT, align='Right', order=42, parent=card)

    rect('Weather hours', left, 236, right, 354, CHIP, radius=18, order=42, parent=card)
    text('Weather note', left + 20, right - 20, 295, '', 'regular', 15, DIM, align='Center', order=43, parent=card)
    wide = (right - left) / 8
    for i in range(8):
        cx = left + wide * (i + 0.5)
        hour = obj('Weather hour %d' % i, cx, 295, card)
        text('Weather hour time %d' % i, cx - 40, cx + 40, 256, '', 'regular', 14, SOFT, align='Center', order=43,
             parent=hour)
        sprite('Weather hour icon %d' % i, cx, 284, 'icon_cloud', 26, 26, tint=TEXT, order=43, parent=hour)
        text('Weather hour degrees %d' % i, cx - 40, cx + 40, 313, '', 'semibold', 17, align='Center', order=43, parent=hour)
        text('Weather hour rain %d' % i, cx - 40, cx + 40, 335, '', 'medium', 12, COOL, align='Center', order=43,
             parent=hour)
    for i in range(5):
        y = 385 + 41 * i
        day = obj('Weather day %d' % i, SW / 2, y, card)
        text('Weather day name %d' % i, left + 4, left + 130, y, '', 'medium', 16, order=42, parent=day)
        sprite('Weather day icon %d' % i, left + 152, y, 'icon_cloud', 26, 26, tint=TEXT, order=42, parent=day)
        text('Weather day rain %d' % i, left + 174, left + 244, y, '', 'medium', 13, COOL, order=42, parent=day)
        text('Weather day low %d' % i, left + 246, left + 296, y, '', 'regular', 16, SOFT, align='Right', order=42,
             parent=day)
        rect('Weather day bar %d' % i, left + 312, y - 3, right - 62, y + 3, TRACK, radius=3, order=42, parent=day)
        shape(obj('Weather day span %d' % i, left + 440, y, day), 60, 6, AMBER, radius=3, order=43)
        text('Weather day high %d' % i, right - 50, right - 4, y, '', 'semibold', 16, align='Right', order=42, parent=day)


def warning_page():
    """Water, smoke or gas: over everything, also the art. Only its button puts it away."""
    page = obj('Warning page', SW / 2, SH / 2)
    page.active = False
    back = obj('Warning back', SW / 2, SH / 2, page)
    shape(back, SW, SH + PAST * 2, '#3A0E14FF', order=WARNING)
    collider(back, SW, SH + PAST * 2)
    cx = SW / 2
    ring = obj('Warning ring', cx, 126, page)
    shape(ring, 116, 116, RED[:7] + '00', kind='Ellipse', order=WARNING + 1)
    dot = obj('Warning dot', cx, 126, page)
    shape(dot, 116, 116, RED, kind='Ellipse', order=WARNING + 2)
    for art in ('drop', 'flame', 'cloud'):
        sprite('Warning ' + art, cx, 126, 'large_' + art, 78, 78, tint=WHITE, order=WARNING + 3, parent=page).active = False
    text('Warning what', 40, SW - 40, 252, '', 'semibold', 56, align='Center', order=WARNING + 2, parent=page, h=72)
    text('Warning where', 112, SW - 112, 314, '', 'semibold', 30, align='Center', order=WARNING + 2, parent=page, h=42)
    text('Warning since', 112, SW - 112, 354, '', 'regular', 18, '#E3C4C8FF', align='Center', order=WARNING + 2,
         parent=page)
    text('Warning advice', 40, SW - 40, 408, '', 'medium', 22, align='Center', order=WARNING + 2, parent=page, h=34)
    text('Warning more', 112, SW - 112, 446, '', 'medium', 17, AMBER, align='Center', order=WARNING + 2, parent=page)
    chip('Warning seen', cx - 150, 486, cx + 150, 550, 'I have seen it', TEXT, DARK_TEXT, order=WARNING + 2, size=20,
         kind='semibold', parent=page)


def build():
    root_children = []

    cam = obj('Camera', SW / 2, SH / 2)
    cam.add('DekiRendering::CameraComponent', clearColor=BG, clearEveryFrame=True, orthoHeight=SH / PPM,
            orthoLeastWidth=SW / PPM,
            projection='Orthographic', pixelGrid='Screen', pixelPerfect=False, pixelSnap=True, nearPlane=0.1, farPlane=100.0,
            fieldOfView=60.0, litUpToSortOrder=2147483647)

    # The header's backdrop stays put; each page has its own under it, which
    # slides with the page. Beyond them the camera clears to the same colour.
    backdrop('Header backdrop', SW / 2, HEADER / 2, SW, HEADER, order=-20)

    # ---- Header
    header = group('Group header', SW / 2, 44)
    # Beside the menu, or where that is while a page is over it (Pages)
    GROUP[0] = obj('Header left', SW / 2, 44)
    text('Greeting', 104, 390, 36, 'Hello', 'semibold', 26)
    # As far as the bell while the home cannot be reached: the door and the
    # vacuum are not there then
    text('Date', 104, 690, 63, '', 'regular', 15, DIM)
    # Over both, while the line under the greeting opens something (Header)
    notice = rect('Notice', 92, 16, 388, 80, CLEAR, radius=20, order=0)
    button(notice, 296, 64)
    notice.active = False
    # In place of both while there is water, smoke or gas: what, and where
    alarm = rect('Alarm', 90, 13, 388, 71, '#C22F3BFF', radius=18, order=0)
    button(alarm, 298, 64)
    alarm.active = False
    dot = obj('Alarm dot', 120, 42, alarm)
    shape(dot, 38, 38, '#FFFFFF2E', kind='Ellipse', order=1)
    for icon in ('drop', 'flame', 'cloud'):
        sprite('Alarm ' + icon, 120, 42, 'icon_' + icon, 22, 22, tint=WHITE, order=2, parent=dot).active = False
    text('Alarm what', 150, 354, 32, '', 'semibold', 18, WHITE, order=2, parent=alarm)
    text('Alarm where', 150, 354, 54, '', 'medium', 14, '#FFE1E1FF', order=2, parent=alarm)
    sprite('Alarm open', 370, 42, 'icon_chevron', 18, 18, tint='#FFFFFFB4', order=2, parent=alarm)

    # The door and the vacuum, each only while there is something to see to
    door = rect('Door', 398, 24, 528, 64, CLEAR, radius=20, order=0)
    button(door, 130, 40)
    door.active = False
    sprite('Lock icon', 418, 44, 'icon_lock', 22, 22, tint=AMBER, order=2, parent=door)
    un = sprite('Unlock icon', 418, 44, 'icon_unlock', 22, 22, tint=AMBER, order=2, parent=door)
    un.active = False
    text('Door text', 438, 528, 44, '', 'medium', 14, parent=door, order=2)

    robo = rect('Robot chip', 522, 24, 676, 64, CLEAR, radius=20, order=0)
    button(robo, 154, 40)
    robo.active = False
    sprite('Robot chip icon', 540, 44, 'icon_vacuum', 22, 22, tint=ACCENT, order=2, parent=robo)
    text('Robot text', 560, 676, 44, '', 'medium', 14, parent=robo, order=2)

    GROUP[0] = header

    # The notifications; there once there is a home
    bell = obj('Bell chip', 714, 44)
    shape(bell, 40, 40, CLEAR, kind='Ellipse')
    button(bell, 48, 48)
    sprite('Bell chip icon', 714, 44, 'icon_bell', 26, 26, tint=DIM, order=2, parent=bell)
    shape(obj('Bell chip dot', 724, 34, bell), 9, 9, AMBER[:7] + '00', kind='Ellipse', order=3)
    bell.active = False

    # The menu has it once there is a home
    gear = obj('Settings chip', 714, 44)
    shape(gear, 40, 40, CLEAR, kind='Ellipse')
    button(gear, 48, 48)
    sprite('Settings chip icon', 714, 44, 'icon_gear', 26, 26, tint=DIM, order=2, parent=gear)

    # Wi-Fi: the signal, or a dot when it wants setting up; a tap opens its page.
    wifi = obj('Wifi chip', 764, 44)
    shape(wifi, 40, 40, CLEAR, kind='Ellipse')
    button(wifi, 44, 44)
    for name, art in (('off', 'icon_wifi_off'), ('low', 'icon_wifi_low'), ('mid', 'icon_wifi_mid'),
                      ('full', 'icon_wifi')):
        icon = sprite('Wifi chip ' + name, 764, 44, art, 26, 26, tint=DIM, order=2, parent=wifi)
        icon.active = name == 'off'
    shape(obj('Wifi chip dot', 776, 33, wifi), 7, 7, AMBER, kind='Ellipse', order=3)

    # The sky outside: the one that Home Assistant says shows (Header)
    sprite('Weather icon', 812, 44, 'icon_cloud_sun', 28, 28, tint=TOLD, order=2).active = False
    sprite('Weather sun', 812, 44, 'icon_sun', 26, 26, tint='#FFD58AFF', order=2).active = False
    sprite('Weather moon', 812, 44, 'icon_moon', 27, 27, tint=TOLD, order=2).active = False
    sprite('Weather cloud', 812, 44, 'icon_cloud', 28, 28, tint=TOLD, order=2).active = False
    sprite('Weather rain', 812, 44, 'icon_rain', 28, 28, tint=COOL, order=2).active = False
    sprite('Weather snow', 812, 44, 'icon_snow', 27, 27, tint=TOLD, order=2).active = False
    text('Weather', 830, 876, 44, '', 'semibold', 20)
    # The hours and days ahead (WeatherPage)
    ahead = rect('Weather chip', 792, 20, 876, 68, CLEAR, radius=20, order=0)
    button(ahead, 84, 48)
    ahead.active = False
    # A tap on the clock shows the frames a second after the date.
    clock = text('Clock', 870, 998, 42, '', 'semibold', 40, align='Right', h=50)
    button(clock, 128, 50)

    # ---- The same line while the panel is being changed
    GROUP[0] = None
    bar = obj('Edit bar', SW / 2, 44)
    bar.active = False
    text('Edit title', 104, 586, 36, 'Change your panel', 'semibold', 26, parent=bar)
    text('Edit hint', 104, 730, 63, 'Tap a pencil to change that part', 'regular', 15, DIM, parent=bar)
    add = rect('Edit add', 734, 24, 870, 64, CHIP, radius=20, order=1, parent=bar)
    button(add, 140, 52)
    sprite('Edit add icon', 760, 44, 'icon_plus', 22, 22, tint=TEXT, order=2, parent=add)
    text('Edit add text', 778, 868, 44, 'Show more', 'medium', 15, order=2, parent=add)
    chip('Edit done', 880, 24, 1000, 64, 'Done', ACCENT, DARK_TEXT, order=1, size=15, kind='semibold', parent=bar)
    # How to change the panel: the first time, and from the settings. The shade
    # behind it takes the taps, and one there closes it too; the card is in it,
    # not beside it, as both would have a tap on the card
    guide = obj('Edit guide', SW / 2, SH / 2)
    guide.active = False
    shade = shade_over('Edit guide shade', 0, 0, SW, SH, '#05080DC0', order=40, parent=guide)
    button(shade, SW, SH)
    card = rect('Edit guide card', 222, 96, 802, 566, POPUP, radius=24, order=41, parent=shade)
    collider(card, 580, 470)
    text('Edit guide title', 254, 770, 134, 'How to change your panel', 'semibold', 24, order=42, parent=card)
    steps = (('dots', 'Hold the menu on the left', 'The page you hold opens, ready to be changed'),
             ('pencil', 'Tap a pencil', 'Rename a page, give it another icon, or take it off'),
             ('bulb', 'Drag a tile', 'It goes where you drop it. Pull its corner to make it bigger'),
             ('plus', 'Tap Show more', 'Lights, cameras, music, energy: tick what this page shows'),
             ('house', 'Rooms fill themselves', 'They show your devices as Home Assistant has them'))
    for i, (icon, head, line) in enumerate(steps):
        y = 192 + 62 * i
        dot = obj('Edit guide dot %d' % i, 282, y, card)
        shape(dot, 44, 44, ACCENT, kind='Ellipse', order=42)
        sprite('Edit guide icon %d' % i, 282, y, 'icon_' + icon, 22, 22, tint=DARK_TEXT, order=43, parent=dot)
        text('Edit guide head %d' % i, 322, 770, y - 11, head, 'semibold', 17, order=42, parent=card)
        text('Edit guide line %d' % i, 322, 770, y + 12, line, 'regular', 14, SOFT, order=42, parent=card)
    text('Edit guide foot', 254, 600, 512, 'New devices are added in Home Assistant, not here. Renaming a device renames it there too.',
         'regular', 14, DIM, order=42, parent=card, h=44)
    chip('Edit guide ok', 616, 490, 770, 536, 'Got it', ACCENT, DARK_TEXT, order=42, size=16, kind='semibold',
         parent=card)

    weather_page()

    # On Home, which has no header: what has to be said all the same
    note = rect('Home note', 340, 14, 700, 54, ACCENT, radius=20, order=32)
    button(note, 360, 60)
    note.active = False
    text('Home note text', 250, 790, 34, '', 'semibold', 15, DARK_TEXT, align='Center', order=34, parent=note)

    # Once, for somebody new here
    tip = rect('Edit tip', 322, 26, 682, 62, ACCENT, radius=18, order=32)
    tip.active = False
    text('Edit tip text', 326, 678, 44, 'Hold the menu on the left to change what you see', 'semibold', 14, DARK_TEXT, align='Center',
         order=34, parent=tip)

    # ---- The icons that are picked while it runs, for the menu and the tiles:
    # never shown themselves, they lend their picture (IconArt)
    GROUP[0] = None
    art = obj('Icon art', SW / 2, SH / 2)
    art.active = False
    for name in ICON_ART:
        sprite('Art ' + name, SW / 2, SH / 2, 'icon_' + name, 32, 32, parent=art)

    # ---- The side menu: a button for each page, in a list that scrolls when
    # there are more than fit. Each is a rail-item.scene, which Rail fills.
    rail = obj('Rail', 48, 333)
    backdrop('Rail backdrop', 44, SH / 2, 88, SH, order=-20, parent=rail)
    gear = obj('Rail gear', 48, 556, rail)
    shape(gear, 56, 56, CLEAR, radius=16, order=1)
    button(gear, 88, 72)
    sprite('Rail gear icon', 48, 556, 'icon_gear', 30, 30, tint=DIM, order=2, parent=gear)
    scroll = obj('Rail scroll', 48, RAIL_CY, rail)
    scroll.add('DekiInput::InputCollider', width=m(92), height=m(RAIL_TALL), consumeInput=False, paddingBottom=0.0,
               paddingLeft=0.0, paddingRight=0.0, paddingTop=0.0)
    scroll.add('Deki2D::ScrollComponent', inputCollider=scroll.id, mode='Template', itemScene=RAIL_ITEM_GUID,
               direction='Vertical', itemSpacing=0.0, paddingTop=0.0, paddingBottom=0.0, paddingLeft=0.0,
               paddingRight=0.0, deceleration=0.95, bounceStiffness=0.15, enableBounce=True, enableInertia=True,
               reverseDrag=False)
    window = obj('Clip', 48, RAIL_CY, scroll)
    window.add('Deki2D::ClipComponent', width=m(92), height=m(RAIL_TALL), sortingOrder=1)
    item = obj('Template', 48, RAIL_CY, window)
    item.add('Deki2D::ScrollElement', width=m(92), height=m(RAIL_STEP))

    # ---- The page of tiles, with the picked room beside them. Switched off
    # while another page covers it.
    page_home = obj('Page home', SW / 2, PAGE_CY)
    backdrop('Home backdrop', BACK_CX, BACK_CY, 932 + LAP, SH - HEADER + LAP, order=-20, parent=page_home)

    # ---- The tiles: the rooms, or everything of one kind. The code lays them
    # out, as many as there are (RoomBoard).
    group('Group board', 360, 294, page_home)
    # The floors
    for i in range(6):
        chip('Level %d' % i, LEFT + 80 * i, 84, LEFT + 80 * i + 76, 124, 'Level', color=CLEAR, order=3, size=16)
    # A home with one floor: what is shown; and the way out of a room
    text('Board title', LEFT + 4, 500, 104, 'Lights', 'semibold', 20, order=3).active = False
    back = rect('Board back', LEFT, 84, LEFT + 40, 124, CHIP, radius=20, order=3)
    button(back, 56, 52)
    sprite('Board back icon', LEFT + 19, 104, 'icon_back', 22, 22, tint=TEXT, order=4, parent=back)
    back.active = False
    # The page the room is on, which leads back to it as well, and the room
    chip('Board crumb', LEFT + 48, 84, LEFT + 148, 124, 'Rooms', color=CLEAR, text_color=DIM, order=3,
         size=20, kind='semibold').active = False
    sprite('Board crumb next', LEFT + 158, 104, 'icon_chevron', 20, 20, tint=DIM, order=4).active = False
    text('Board info', 400, 616, 104, '', 'regular', 14, DIM, align='Right', order=3).active = False
    # For all of them at once
    chip('Board all 0', 796, 84, 896, 124, 'Open all', color=CLEAR, text_color=ACCENT, order=3, size=15)
    chip('Board all 1', 904, 84, RIGHT, 124, 'Close all', color=CLEAR, text_color=ACCENT, order=3, size=15)
    text('Board note', 130, 590, 294, 'No rooms yet', 'regular', 15, DIM,
         align='Center', order=3).active = False
    # The one under a finger that moves it, over all the others
    board_tile('Board held', 360, 294, 20).active = False
    # Round a tile whose corner is pulled: as large as the finger makes it
    pull = obj('Board pull', 360, 294)
    pull.active = False
    outline(obj('Board pull frame', 360, 294, pull), 184, 160, ACCENT, 16, 3.0, 25)
    sprite('Board pull grip', 436, 358, 'icon_grip', 24, 24, tint=ACCENT, order=25, parent=pull)
    # The rows of tiles scroll in it; each is a room-row.scene
    scroll = obj('Board scroll', 360, 294)
    scroll.add('DekiInput::InputCollider', width=m(520), height=m(416), consumeInput=False, paddingBottom=0.0,
               paddingLeft=0.0, paddingRight=0.0, paddingTop=0.0)
    scroll.add('Deki2D::ScrollComponent', inputCollider=scroll.id, mode='Template', itemScene=ROW_GUID,
               direction='Vertical', itemSpacing=m(10), paddingTop=m(14), paddingBottom=m(14), paddingLeft=0.0,
               paddingRight=0.0, deceleration=0.95, bounceStiffness=0.15, enableBounce=True, enableInertia=True,
               reverseDrag=False)
    window = obj('Clip', 360, 294, scroll)
    window.add('Deki2D::ClipComponent', width=m(520), height=m(416), sortingOrder=3)
    row = obj('Template', 360, 294, window)
    row.add('Deki2D::ScrollElement', width=m(520), height=m(160))
    # Tiles that go on below fade out
    sprite('Fade low left', 358, 487, 'fade_wide', 540, 42, tint=FADE, order=7)
    sprite('Fade low right', 820, 487, 'fade_narrow', 384, 42, tint=FADE, order=7)
    sprite('Fade left', 358, 565, 'fade_wide', 540, 42, tint=FADE, order=7)
    sprite('Fade right', 820, 565, 'fade_narrow', 384, 42, tint=FADE, order=7)
    # The same above, once they are scrolled
    for name, x, art, wide in (('left', 358, 'fade_wide', 540), ('right', 820, 'fade_narrow', 384)):
        o = sprite('Fade top ' + name, x, 151, art, wide, 42, tint=FADE, order=7)
        o.components[0]['properties']['flipVertical'] = True
        o.active = False

    # Over all of them while the home cannot be reached (RoomBoard)
    shade_over('Board veil', 92 - 12, 0, SW + 20, SH, BG[:7] + '80', order=7, parent=page_home).active = False

    # ---- The card beside them, or over them on a page of somebody's own. Its
    # orders are over those of the tiles
    GROUP[0] = None
    panel = obj('Room panel', 818, 334, page_home)
    # Under it on Home, where it lies over the tiles (TileSide)
    shade = shade_over('Room shade', -100, -100, SW + 100, SH + 200, '#05080DA0', order=7, parent=panel)
    button(shade, SW + 200, SH + 300)
    shade.active = False
    card = rect('Room card', 632, 84, RIGHT, 584, CHIP, radius=16, order=8, parent=panel)
    collider(card, RIGHT - 632, 500)
    inspector(panel)

    # ---- Changing a scene button, in the same place (SceneEdit)
    group('Group scene edit', 818, 334, panel).active = False
    text('Scene edit title', 652, 904, 108, '', 'semibold', 20, order=12)
    main = obj('Scene edit main', 818, 334)
    text('Scene edit note', 652, 992, 134, 'Set your home as you like it, then keep it', 'regular', 13, DIM, order=12,
         parent=main)
    chip('Scene edit rename', 908, 92, 992, 124, 'Rename', color=CLEAR, text_color=ACCENT, order=11, size=14,
         parent=main)
    for p, (label, art) in enumerate((('Lights', 'icon_bulb'), ('Heating', 'icon_flame'), ('Blinds', 'icon_blinds'),
                                      ('Plugs and fans', 'icon_plug'))):
        cy = 190 + 68 * p
        row = rect('Scene part %d' % p, 644, cy - 27, 992, cy + 27, CLEAR, radius=16, order=11, parent=main)
        button(row, 348, 58)
        sprite('Scene part icon %d' % p, 674, cy, art, 27, 27, tint=DIM, order=12, parent=row)
        text('Scene part name %d' % p, 702, 912, cy - 10, label, 'medium', 15, order=12, parent=row)
        text('Scene part state %d' % p, 702, 912, cy + 11, '', 'regular', 12, DIM, order=12, parent=row)
        track = obj('Scene part track %d' % p, 952, cy, row)
        shape(track, 56, 32, TRACK, radius=16, order=12)
        walls('Scene part walls %d' % p, 952, cy, 56, 32, radius=16, order=1, parent=track)
        grip('Scene part knob %d' % p, 940, cy, 26, 26, order=13, parent=row)
    chip('Scene edit keep', 644, 458, 992, 510, 'Keep my home as it is now', ACCENT, DARK_TEXT, order=11, size=16,
         kind='semibold', parent=main)
    chip('Scene edit empty', 644, 524, 834, 568, 'Remove this button', order=11, parent=main)
    chip('Scene edit close', 842, 524, 992, 568, 'Cancel', order=11, parent=main)
    typing = obj('Scene edit typing', 818, 334)
    typing.active = False
    box = obj('Scene edit name', 818, 154, typing)
    box.add('Deki2D::TextareaComponent', inputCollider=box.id, text='', placeholder='Such as Good night', maxLength=24,
            oneLine=True, password=False, isEnabled=True, width=m(348), height=m(44))
    collider(box, 348, 44)
    carved('Box', 818, 154, 348, 44, CHIP, radius=10, order=11, parent=box)
    text('Text', 656, 980, 154, '', 'medium', 16, order=12, parent=box)
    text('Placeholder', 656, 980, 154, 'Such as Good night', 'regular', 16, DIM, order=12, parent=box)
    shape(obj('Cursor', 660, 154, box), 2, 22, ACCENT, order=13)
    shape(obj('Focus', 818, 154, box), 348, 44, ACCENT[:7] + '00', radius=10, line=2.0, order=13)
    keys = obj('Scene edit keys', 818, 342, typing)
    keys.add('Deki2D::KeyboardComponent', inputCollider=keys.id, target=box.id, mode='Lower', isEnabled=True,
             width=m(348), height=m(300))
    collider(keys, 348, 300)
    shape(obj('Caps', 818, 342, keys), 348, 300, TRACK, kind='Custom', order=11)
    shape(obj('Specials', 818, 342, keys), 348, 300, CHIP, kind='Custom', order=11)
    shape(obj('Light', 818, 342, keys), 348, 300, '#FFFFFFFF', kind='Custom', order=11, flat=True)
    shape(obj('Shade', 818, 342, keys), 348, 300, '#000000FF', kind='Custom', order=11, flat=True)
    shape(obj('Press', 818, 342, keys), 32, 60, ACCENT[:7] + 'AA', radius=6, order=12)
    for k in range(31):
        text('Key%d' % k, 798, 838, 342, '', 'medium', 16, align='Center', order=13, parent=keys)
    key_icons('Scene edit keys', 818, 342, 348, 300, 14, 22, typing)
    chip('Scene edit cancel', 644, 516, 780, 568, 'Cancel', order=11, size=15, parent=typing)
    chip('Scene edit use', 788, 516, 992, 568, 'Next', ACCENT, DARK_TEXT, order=11, size=16, kind='semibold',
         parent=typing)

    # ---- What there is to change of the room, in the card's place
    GROUP[0] = None
    room_cover(page_home)
    faces(page_home)

    # ---- One camera over the whole page (CameraView)
    view = rect('Camera view', LEFT, 84, RIGHT, 584, CHIP, radius=16, order=14, parent=page_home)
    view.active = False
    sprite('Camera view picture', 550, 334, None, 904, 488, order=15, parent=view).active = False
    text('Camera view name', 124, 800, 538, '', 'semibold', 22, WHITE, order=16, parent=view)
    text('Camera view note', 124, 800, 564, '', 'regular', 14, WHITE, order=16, parent=view)
    cross = obj('Camera view close', 966, 122, view)
    shape(cross, 48, 48, SCRIM, kind='Ellipse', order=16)
    button(cross, 72, 72)
    sprite('Camera view close icon', 966, 122, 'icon_close', 26, 26, tint=WHITE, order=17, parent=cross)

    # ---- Under the tiles of somebody's own page, while it is changed (TileTools)
    tools = obj('Tile tools', 552, 552, page_home)
    tools.active = False
    text('Tile tools hint', LEFT, RIGHT, 552, 'Drag a tile to move it, or its corner to resize it. Tap it for more', 'regular', 16, DIM,
         align='Center', order=1, parent=tools)
    row = obj('Tile tools buttons', 552, 552, tools)
    row.active = False
    # In Home Assistant, where its name is from
    chip('Tile name', 352, 524, 480, 576, 'Rename', order=1, size=16, parent=row)
    chip('Tile swap', 488, 524, 616, 576, 'Replace', order=1, size=16, parent=row)
    # Red: it cannot be taken back (kRed in Style.h)
    chip('Tile off', 624, 524, 752, 576, 'Remove', color=RED, text_color=DARK_TEXT, order=1, size=16,
         parent=row)

    # ---- Scenes: the buttons under the rooms
    group('Group scenes', 360, 552, page_home)
    # Four across, as wide as the rooms are
    wide = (RIGHT - LEFT - 3 * 12) // 4
    sprite('Scene glow', LEFT + wide / 2, 552, 'glow', wide * 1.5, 120, tint=ACCENT[:7] + '00', order=-1)
    for s in range(4):
        x0 = LEFT + s * (wide + 12)
        b = rect('Scene %d' % s, x0, 520, x0 + wide, 584, CHIP, radius=18, order=0)
        button(b, wide, 64)
        # What suits its name (SceneBar)
        for k, own in enumerate(('icon_sun', 'icon_film', 'icon_moon', 'icon_away', 'icon_power', 'icon_spark',
                                 'icon_plus', 'icon_pencil')):
            sprite('Scene icon %d %d' % (s, k), x0 + 38, 552, own, 34, 34, tint=TOLD, order=2,
                   parent=b).active = False
        text('Scene name %d' % s, x0 + 66, x0 + wide - 12, 552, '', 'medium', 17, TEXT, parent=b, order=2)

    GROUP[0] = None
    welcome_page()
    wifi_page()
    setup_page()

    GROUP[0] = None
    for i in range(5):
        r = obj('Ripple %d' % i, 0, 0)
        shape(r, 10, 10, '#FFFFFF00', kind='Ellipse', line=2.0, order=60)
        r.active = False

    art_page()
    warning_page()

    app = obj('App', SW / 2, SH / 2)
    app.add('SmartHome', fadeSpeed=6.0)

    root = {'active': True, 'children': [o.json() for o in TOP], 'components': [], 'id': 1, 'name': 'Root',
            'transform': {'rotation': 0.0, 'scaleX': 1.0, 'scaleY': 1.0, 'x': 0.0, 'y': 0.0}}
    return {'formatVersion': 1, 'objects': [root]}


def write(scene, name, guid):
    path = os.path.join(ROOT, 'assets', 'scenes', name)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        json.dump(scene, f, indent=2, ensure_ascii=False)
    data = path + '.data'
    if not os.path.exists(data):
        with open(data, 'w', encoding='utf-8', newline='\n') as f:
            json.dump({'formatVersion': 1, 'guid': guid}, f, indent=2)
    print('wrote', path)


def main():
    write(room_row(), 'room-row.scene', ROW_GUID)
    write(setup_row(), 'setup-row.scene', SETUP_ROW_GUID)
    write(rail_item(), 'rail-item.scene', RAIL_ITEM_GUID)
    write(build(), 'home.scene', det_guid('home-demo:scene'))


if __name__ == '__main__':
    main()
