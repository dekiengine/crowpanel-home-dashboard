"""Renders the small pictures on the room tiles.

blender --background --python tools/rooms/room_models.py -- <out folder> [name ...]
Each is a handful of rounded blocks under one light, seen from one corner, on
nothing. make_rooms.py makes the panel's pictures of them.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

ARGS = sys.argv[sys.argv.index('--') + 1:]
OUT, ONLY = ARGS[0], ARGS[1:]
SIZE = 576


def hex_rgb(code):
    def linear(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    return tuple(linear(int(code[i:i + 2], 16)) for i in (0, 2, 4)) + (1.0,)


# All of one grey blue, as the panel's icons are: how light each thing is, from
# the darkest to the lightest
SHADES = dict(cream=0.92, white=0.96, blue=0.53, navy=0.33, sky=0.74, amber=0.75, coral=0.63, wood=0.62,
             dark_wood=0.45, green=0.61, leaf=0.5, grey=0.72, steel=0.82, ink=0.2, teal=0.61, sand=0.82, rose=0.73,
             glass=0.86, screen=1.4, glow=1.4)
DARK, LIGHT = (0x38, 0x43, 0x58), (0x74, 0x82, 0x9C)
_made = {}


def mat(name):
    """Matt: nothing on the panel shines."""
    if name not in _made:
        material = bpy.data.materials.new(name)
        material.use_nodes = True
        node = next(n for n in material.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        colour = ''.join('%02X' % round(a + (b - a) * SHADES[name]) for a, b in zip(DARK, LIGHT))
        node.inputs['Base Color'].default_value = hex_rgb(colour)
        node.inputs['Roughness'].default_value = 0.95
        node.inputs['Specular IOR Level'].default_value = 0.1
        _made[name] = material
    return _made[name]


def dress(o, colour, bevel=0.0, segments=5):
    o.data.materials.append(mat(colour))
    if bevel:
        b = o.modifiers.new('Bevel', 'BEVEL')
        b.width, b.segments, b.limit_method = bevel, segments, 'ANGLE'
    for p in o.data.polygons:
        p.use_smooth = True
    return o


def box(x, y, z, w, d, h, colour, r=0.06, turn=0.0, tilt=0.0):
    """Its foot's middle is at x, y, z."""
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z + h / 2), rotation=(tilt, 0, turn))
    o = bpy.context.object
    o.scale = (w, d, h)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    return dress(o, colour, min(r, w * 0.49, d * 0.49, h * 0.49))


def tube(x, y, z, radius, h, colour, r=0.03, top=None, turn=(0, 0, 0)):
    bpy.ops.mesh.primitive_cone_add(vertices=64, radius1=radius, radius2=radius if top is None else top, depth=h,
                                    location=(x, y, z + h / 2), rotation=turn)
    return dress(bpy.context.object, colour, r)


def ball(x, y, z, radius, colour, squash=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=24, radius=radius, location=(x, y, z))
    o = bpy.context.object
    o.scale = squash
    return dress(o, colour)


def ring(x, y, z, radius, thick, colour, turn=(0, 0, 0)):
    bpy.ops.mesh.primitive_torus_add(major_segments=64, minor_segments=20, major_radius=radius, minor_radius=thick,
                                     location=(x, y, z), rotation=turn)
    return dress(bpy.context.object, colour)


def legs(x, y, w, d, h, colour, radius=0.05):
    for sx in (-1, 1):
        for sy in (-1, 1):
            tube(x + sx * w / 2, y + sy * d / 2, 0, radius, h, colour, r=0.01)


def plant(x, y, z, size=1.0, pot='cream'):
    tube(x, y, z, 0.2 * size, 0.36 * size, pot, top=0.27 * size, r=0.03)
    for i in range(9):
        a, up = i * 2.4, 0.55 + 0.11 * (i % 4)
        lean = 0.5 - 0.1 * (i % 3)
        o = ball(x + math.cos(a) * lean * 0.5 * size, y + math.sin(a) * lean * 0.5 * size, z + up * size, 0.3 * size,
                 'leaf' if i % 2 else 'green', squash=(0.42, 0.16, 1.0))
        o.rotation_euler = (0, lean, a)


def lamp(x, y, h=2.0):
    tube(x, y, 0, 0.24, 0.06, 'ink', r=0.02)
    tube(x, y, 0.05, 0.03, h - 0.3, 'ink', r=0.0)
    tube(x, y, h - 0.5, 0.34, 0.42, 'glow', top=0.22, r=0.02)


# The corner at the front is at -x, -y: what faces the eye looks that way. The
# light comes from the left.

def sofa():
    box(0, 0.45, 0.2, 2.6, 0.45, 1.15, 'blue', 0.18)
    box(0, -0.05, 0.16, 2.5, 1.1, 0.42, 'blue', 0.12)
    for s in (-1, 1):
        box(s * 1.28, 0.0, 0.16, 0.36, 1.25, 0.82, 'blue', 0.16)
        box(s * 0.53, -0.1, 0.55, 1.02, 0.95, 0.26, 'sky', 0.11)
    box(-0.72, 0.16, 0.84, 0.6, 0.2, 0.56, 'amber', 0.1, turn=0.12, tilt=-0.25)
    legs(0, 0, 2.5, 0.9, 0.2, 'dark_wood')
    lamp(1.85, 0.45, 2.35)


def tv():
    box(0, 0.1, 0.16, 2.9, 0.75, 0.5, 'wood', 0.06)
    for s in (-1, 0, 1):
        box(s * 0.94, -0.28, 0.23, 0.86, 0.04, 0.36, 'cream', 0.03)
    legs(0, 0.1, 2.5, 0.5, 0.18, 'ink')
    box(0, 0.15, 0.66, 0.9, 0.35, 0.07, 'ink', 0.03)
    box(0, 0.2, 0.78, 2.6, 0.12, 1.5, 'ink', 0.05)
    box(0, 0.12, 0.84, 2.46, 0.03, 1.38, 'screen', 0.01)
    ball(0.62, 0.11, 1.75, 0.2, 'glow', squash=(1, 0.1, 1))
    plant(1.75, 0.0, 0, 1.15)


def bed():
    box(0, 1.35, 0, 2.3, 0.2, 1.35, 'wood', 0.1)
    box(0, 0, 0.14, 2.2, 2.7, 0.34, 'wood', 0.08)
    box(0, 0, 0.42, 2.1, 2.6, 0.36, 'white', 0.14)
    box(0, -0.42, 0.52, 2.2, 1.85, 0.34, 'blue', 0.14)
    box(0, 0.42, 0.6, 2.22, 0.4, 0.3, 'sky', 0.12)
    for s in (-1, 1):
        box(s * 0.52, 0.95, 0.72, 0.88, 0.5, 0.26, 'white', 0.12, tilt=0.3)
    box(-1.62, 1.1, 0, 0.6, 0.6, 0.62, 'cream', 0.06)
    tube(-1.62, 1.1, 0.62, 0.12, 0.22, 'ink', r=0.02)
    tube(-1.62, 1.1, 0.82, 0.26, 0.3, 'glow', top=0.17, r=0.02)


def kids():
    box(-0.55, 0.1, 0, 0.8, 0.8, 0.8, 'coral', 0.1)
    box(0.42, 0.3, 0, 0.8, 0.8, 0.8, 'blue', 0.1, turn=0.15)
    box(-0.08, 0.22, 0.8, 0.8, 0.8, 0.8, 'amber', 0.1, turn=-0.2)
    for i, colour in enumerate(('teal', 'cream', 'rose', 'sky')):
        ring(-1.1, -0.95, 0.12 + 0.19 * i, 0.34 - 0.06 * i, 0.12, colour)
    ball(-1.1, -0.95, 0.94, 0.15, 'amber')
    ball(0.72, -0.85, 0.4, 0.4, 'white')
    ring(0.72, -0.85, 0.4, 0.375, 0.05, 'coral', turn=(0.5, 0.5, 0))


def kitchen():
    box(0, 0, 0, 2.4, 1.1, 1.15, 'cream', 0.06)
    box(0, -0.02, 1.15, 2.5, 1.18, 0.12, 'wood', 0.04)
    box(-0.55, -0.56, 0.16, 1.0, 0.05, 0.76, 'ink', 0.05)
    box(-0.55, -0.6, 0.28, 0.76, 0.03, 0.46, 'glow', 0.04)
    tube(-0.55, -0.64, 0.86, 0.035, 0.8, 'steel', r=0.01, turn=(0, math.pi / 2, 0)).location.z = 0.86
    for k in range(2):
        box(0.62, -0.56, 0.14 + 0.46 * k, 1.0, 0.05, 0.4, 'white', 0.04)
        box(0.62, -0.61, 0.38 + 0.46 * k, 0.3, 0.05, 0.05, 'steel', 0.02)
    box(-0.55, 0, 1.26, 1.05, 0.86, 0.04, 'ink', 0.02)
    tube(-0.55, 0.02, 1.3, 0.38, 0.46, 'coral', r=0.06)
    tube(-0.55, 0.02, 1.76, 0.39, 0.07, 'coral', r=0.03)
    ball(-0.55, 0.02, 1.88, 0.07, 'ink')
    for s in (-1, 1):
        box(-0.55 + s * 0.44, 0.02, 1.55, 0.16, 0.2, 0.07, 'ink', 0.03)
    plant(0.75, 0.12, 1.27, 0.8, 'teal')


def dining():
    tube(0, 0, 1.05, 1.15, 0.12, 'wood', r=0.05)
    tube(0, 0, 0.05, 0.1, 1.0, 'dark_wood', r=0.0)
    tube(0, 0, 0, 0.55, 0.08, 'dark_wood', r=0.03)
    for x, y, a in ((-1.45, 0.1, math.pi / 2), (0.15, -1.45, math.pi), (0.2, 1.5, 0.0), (1.5, 0.1, -math.pi / 2)):
        box(x, y, 0.55, 0.72, 0.72, 0.14, 'teal', 0.06, turn=a)
        box(x - math.sin(a) * 0.32, y + math.cos(a) * 0.32, 0.66, 0.72, 0.1, 0.82, 'teal', 0.05, turn=a)
        legs(x, y, 0.5, 0.5, 0.56, 'dark_wood', 0.04)
    tube(0, 0, 1.17, 0.13, 0.4, 'cream', top=0.09, r=0.03)
    for i in range(5):
        a = i * 1.26
        ball(math.cos(a) * 0.15, math.sin(a) * 0.15, 1.75 + 0.08 * (i % 2), 0.11, 'coral' if i % 2 else 'amber')
    for x, y in ((-0.62, -0.3), (0.45, -0.62)):
        tube(x, y, 1.17, 0.27, 0.04, 'white', r=0.02)


def bath():
    o = box(0, 0, 0.16, 2.8, 1.35, 0.95, 'white', 0.4)
    box(0, 0, 1.0, 2.94, 1.48, 0.12, 'white', 0.06)
    box(0, 0, 1.05, 2.5, 1.06, 0.09, 'glass', 0.04)
    for i in range(16):
        a = i * 2.4
        r = 0.09 * math.sqrt(i) * 1.6
        ball(0.55 + math.cos(a) * r * 1.3, math.sin(a) * r, 1.14, 0.13 + 0.05 * (i % 3), 'white')
    ball(-0.62, -0.1, 1.26, 0.2, 'amber', squash=(1.2, 0.9, 0.8))
    ball(-0.78, -0.16, 1.47, 0.13, 'amber')
    ball(-0.91, -0.2, 1.45, 0.05, 'coral')
    legs(0, 0, 2.1, 0.8, 0.22, 'amber', 0.09)
    tube(1.25, 0.52, 1.1, 0.05, 0.6, 'steel', r=0.01)
    box(1.08, 0.46, 1.64, 0.42, 0.1, 0.1, 'steel', 0.04)
    del o


def toilet():
    box(0, 0.62, 0.62, 1.15, 0.45, 1.0, 'white', 0.12)
    box(0, 0.62, 1.6, 1.24, 0.52, 0.12, 'white', 0.05)
    box(0, 0.62, 1.71, 0.26, 0.16, 0.05, 'steel', 0.02)
    tube(0, -0.1, 0, 0.38, 0.6, 'white', top=0.5, r=0.06).scale = (1, 1.2, 1)
    tube(0, -0.15, 0.58, 0.6, 0.12, 'white', r=0.05).scale = (1, 1.25, 1)
    tube(0, -0.15, 0.7, 0.61, 0.09, 'sky', r=0.04).scale = (1, 1.25, 1)
    tube(-1.1, 0.35, 0, 0.04, 0.95, 'ink', r=0.01)
    tube(-1.1, 0.35, 0, 0.22, 0.05, 'ink', r=0.02)
    tube(-1.1, 0.35, 0.55, 0.23, 0.34, 'cream', r=0.04)
    tube(-1.1, 0.35, 0.16, 0.23, 0.34, 'cream', r=0.04)


def desk():
    box(0, 0, 1.1, 2.7, 1.2, 0.12, 'wood', 0.05)
    box(0.95, 0.0, 0, 0.65, 1.0, 1.1, 'cream', 0.05)
    for k in range(3):
        box(0.95, -0.51, 0.1 + 0.34 * k, 0.55, 0.04, 0.28, 'white', 0.03)
    for y in (-0.48, 0.48):
        tube(-1.2, y, 0, 0.05, 1.1, 'ink', r=0.0)
    box(-0.15, 0.32, 1.22, 0.5, 0.3, 0.04, 'ink', 0.02)
    tube(-0.15, 0.36, 1.24, 0.05, 0.3, 'ink', r=0.0)
    box(-0.15, 0.3, 1.46, 1.45, 0.09, 0.88, 'ink', 0.05)
    box(-0.15, 0.24, 1.52, 1.33, 0.03, 0.76, 'screen', 0.01)
    box(-0.2, -0.25, 1.22, 0.9, 0.3, 0.05, 'white', 0.02)
    tube(0.6, -0.28, 1.22, 0.1, 0.24, 'coral', r=0.02)
    plant(1.0, 0.2, 1.22, 0.75, 'cream')
    box(-0.3, -1.3, 0.62, 0.8, 0.75, 0.16, 'navy', 0.07)
    tube(-0.3, -1.3, 0.1, 0.05, 0.55, 'steel', r=0.0)
    tube(-0.3, -1.3, 0, 0.4, 0.1, 'ink', r=0.04, top=0.1)


def hall():
    box(0, 0.5, 0, 1.5, 0.16, 2.6, 'cream', 0.05)
    box(0, 0.42, 0.06, 1.2, 0.12, 2.36, 'coral', 0.04)
    for z in (0.3, 1.3):
        box(0, 0.35, z, 0.84, 0.05, 0.84, 'rose', 0.04)
    ball(-0.46, 0.27, 1.2, 0.08, 'amber')
    box(0, -0.45, 0, 1.4, 0.85, 0.06, 'navy', 0.03)
    box(0, -0.45, 0.02, 1.16, 0.62, 0.06, 'blue', 0.03)
    plant(1.25, 0.2, 0, 1.35, 'cream')


def stairs():
    for i in range(5):
        box(0, -1.1 + 0.5 * i, 0, 1.6, 0.5, 0.4 * (i + 1), 'cream', 0.03)
        box(0, -1.13 + 0.5 * i, 0.4 * (i + 1), 1.66, 0.56, 0.08, 'wood', 0.03)
    for i in range(0, 5, 2):
        tube(0.74, -1.1 + 0.5 * i, 0.4 * (i + 1), 0.045, 1.05, 'white', r=0.0)
    run = Vector((0, 2.0, 1.6))
    o = box(0.74, -0.1, 1.2, 0.13, run.length + 0.3, 0.12, 'dark_wood', 0.05)
    o.location.z = 2.28
    o.rotation_euler = (math.atan2(run.z, run.y), 0, 0)


def washer():
    box(0, 0, 0, 1.6, 1.4, 1.85, 'white', 0.1)
    box(0, -0.7, 1.5, 1.5, 0.05, 0.26, 'steel', 0.02)
    ball(-0.5, -0.74, 1.63, 0.09, 'ink')
    box(0.35, -0.74, 1.56, 0.5, 0.03, 0.14, 'screen', 0.02)
    ring(0, -0.73, 0.8, 0.52, 0.09, 'steel', turn=(math.pi / 2, 0, 0))
    ball(0, -0.66, 0.8, 0.48, 'glass', squash=(1, 0.3, 1))
    tube(-1.35, -0.1, 0, 0.42, 0.75, 'sand', top=0.52, r=0.05)
    for x, y, c in ((-1.5, -0.15, 'blue'), (-1.18, -0.2, 'coral'), (-1.35, 0.15, 'sky')):
        ball(x, y, 0.8, 0.28, c, squash=(1, 1, 0.75))


def car():
    box(0, 0, 0.3, 3.2, 1.45, 0.62, 'coral', 0.24)
    box(0.12, 0, 0.82, 1.85, 1.28, 0.66, 'coral', 0.26)
    box(0.12, 0, 0.92, 1.62, 1.32, 0.4, 'ink', 0.12)
    box(0.12, 0, 0.92, 1.9, 1.08, 0.4, 'ink', 0.12)
    box(0.12, 0, 0.9, 0.1, 1.34, 0.46, 'coral', 0.03)
    for x in (-0.98, 0.98):
        for s in (-1, 1):
            wheel = tube(x, s * 0.66, 0.0, 0.36, 0.28, 'ink', r=0.06, turn=(math.pi / 2, 0, 0))
            wheel.location.z = 0.36
            hub = tube(x, s * 0.79, 0.0, 0.19, 0.06, 'steel', r=0.02, turn=(math.pi / 2, 0, 0))
            hub.location.z = 0.36
    for s in (-1, 1):
        ball(-1.57, s * 0.46, 0.66, 0.13, 'glow', squash=(0.5, 1, 1))
    box(-1.58, 0, 0.36, 0.1, 1.2, 0.14, 'steel', 0.05)


def tree():
    tube(0, 0, 0, 1.5, 0.22, 'green', r=0.1)
    tube(0.15, 0.2, 0.2, 0.15, 1.1, 'dark_wood', top=0.11, r=0.0)
    for x, y, z, r in ((0.15, 0.2, 1.9, 0.82), (-0.42, 0.0, 1.55, 0.5), (0.72, 0.1, 1.6, 0.52), (0.2, -0.35, 1.6, 0.5)):
        ball(x, y, z, r, 'leaf')
    for x, y, c in ((-0.85, -0.5, 'amber'), (-0.45, -0.95, 'coral'), (0.75, -0.8, 'white'), (0.2, -1.1, 'amber')):
        tube(x, y, 0.2, 0.025, 0.3, 'leaf', r=0.0)
        ball(x, y, 0.55, 0.13, c)


def terrace():
    tube(0.35, 0.5, 0, 0.3, 0.12, 'ink', r=0.04)
    tube(0.35, 0.5, 0.1, 0.05, 2.5, 'cream', r=0.0)
    tube(0.35, 0.5, 2.15, 1.5, 0.55, 'amber', top=0.06, r=0.02)
    ball(0.35, 0.5, 2.74, 0.09, 'cream')
    box(-0.45, -0.45, 0.36, 2.0, 0.85, 0.16, 'white', 0.07)
    back = box(0.72, -0.45, 0.42, 1.0, 0.85, 0.16, 'white', 0.07)
    back.rotation_euler = (0, -0.75, 0)
    back.location.z = 0.78
    legs(-0.35, -0.45, 1.8, 0.6, 0.38, 'wood')


def boxes():
    box(-0.5, 0, 0, 1.3, 1.1, 0.95, 'wood', 0.04)
    box(0.78, 0.2, 0, 1.05, 1.05, 0.8, 'sand', 0.04, turn=0.12)
    box(-0.2, 0.1, 0.95, 1.05, 0.95, 0.75, 'sand', 0.04, turn=-0.18)
    box(-0.5, 0, 0.005, 0.22, 1.12, 0.955, 'cream', 0.01)
    box(0.78, 0.2, 0.005, 0.2, 1.07, 0.805, 'amber', 0.01, turn=0.12)
    box(-0.2, 0.1, 0.955, 0.2, 0.97, 0.755, 'amber', 0.01, turn=-0.18)
    ball(0.62, -0.85, 0.3, 0.3, 'blue')


def gym():
    for s in (-1, 1):
        for k, (r, t) in enumerate(((0.62, 0.22), (0.5, 0.18), (0.36, 0.14))):
            o = tube(s * (0.72 + 0.2 * k), 0.3, 0, r, t, 'blue' if k != 1 else 'navy', r=0.05, turn=(0, math.pi / 2, 0))
            o.location.z = 0.62
    tube(0, 0.3, 0, 0.1, 2.7, 'steel', r=0.02, turn=(0, math.pi / 2, 0)).location.z = 0.62
    ball(-0.35, -0.85, 0.42, 0.46, 'coral', squash=(1, 1, 0.92))
    ring(-0.35, -0.85, 0.86, 0.24, 0.075, 'ink', turn=(math.pi / 2, 0, 0))
    tube(0.75, -0.8, 0, 0.17, 0.7, 'teal', r=0.05)
    tube(0.75, -0.8, 0.7, 0.1, 0.14, 'white', r=0.03)


def corner():
    """For a room whose name says nothing: a chair under a lamp."""
    box(-0.1, 0.35, 0.2, 1.5, 0.4, 1.25, 'teal', 0.18)
    box(-0.1, -0.05, 0.18, 1.4, 1.05, 0.42, 'teal', 0.12)
    for s in (-1, 1):
        box(-0.1 + s * 0.74, -0.05, 0.18, 0.32, 1.1, 0.74, 'teal', 0.14)
    box(-0.1, -0.1, 0.56, 1.12, 0.92, 0.22, 'cream', 0.1)
    legs(-0.1, 0, 1.4, 0.8, 0.2, 'dark_wood')
    lamp(1.3, 0.5, 2.4)
    plant(-1.45, 0.3, 0, 1.2)


ROOMS = dict(sofa=sofa, tv=tv, bed=bed, kids=kids, kitchen=kitchen, dining=dining, bath=bath, toilet=toilet, desk=desk,
             hall=hall, stairs=stairs, washer=washer, car=car, tree=tree, terrace=terrace, boxes=boxes, gym=gym,
             corner=corner)


def light(kind, size, energy, colour, at):
    data = bpy.data.lights.new('Light', 'AREA')
    data.shape, data.size, data.energy, data.color = 'DISK', size, energy, colour
    o = bpy.data.objects.new(kind, data)
    o.location = at
    o.rotation_euler = (Vector((0, 0, 0.8)) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.collection.objects.link(o)


def stage():
    scene = bpy.context.scene
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = 96
    scene.cycles.use_denoising = True
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = SIZE
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGBA'
    scene.view_settings.view_transform = 'Standard'
    scene.render.threads_mode, scene.render.threads = 'FIXED', max(1, (os.cpu_count() or 4) // 2)
    world = bpy.data.worlds.new('World')
    scene.world = world
    world.use_nodes = True
    back = next(n for n in world.node_tree.nodes if n.type == 'BACKGROUND')
    back.inputs['Color'].default_value = (0.8, 0.87, 1.0, 1)
    back.inputs['Strength'].default_value = 0.5
    light('Key', 5.0, 430, (1.0, 0.98, 0.95), (-5.5, -3.2, 6.5))
    light('Fill', 5.0, 60, (0.85, 0.9, 1.0), (5.0, -5.0, 3.0))


def eye():
    """Looks at all there is, as large as fits."""
    bpy.context.view_layer.update()
    data = bpy.data.cameras.new('Eye')
    data.type = 'ORTHO'
    cam = bpy.data.objects.new('Eye', data)
    bpy.context.collection.objects.link(cam)
    bpy.context.scene.camera = cam
    look = Vector((0.62, 1.0, -0.62)).normalized()
    cam.rotation_euler = look.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.view_layer.update()
    right, up = cam.matrix_world.to_3x3().col[0], cam.matrix_world.to_3x3().col[1]
    points = [o.matrix_world @ v.co for o in bpy.context.scene.objects if o.type == 'MESH' for v in o.data.vertices]
    xs, ys = [p.dot(right) for p in points], [p.dot(up) for p in points]
    data.ortho_scale = max(max(xs) - min(xs), max(ys) - min(ys)) * 1.03
    middle = right * ((max(xs) + min(xs)) / 2) + up * ((max(ys) + min(ys)) / 2)
    cam.location = middle - look * 20


for name in ONLY or ROOMS:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    _made.clear()
    stage()
    ROOMS[name]()
    eye()
    bpy.context.scene.render.filepath = os.path.join(OUT, name + '.png')
    bpy.ops.render.render(write_still=True)
    print('rendered', name, flush=True)
