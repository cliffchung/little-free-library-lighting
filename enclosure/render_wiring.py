# The wiring as it goes into the box: every board in its place and every wire routed, rendered in Blender
# (headless) from the same sizes as the box:
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/render_wiring.py
#
# Writes img/wiring-top.svg (straight down, every part and entry labelled) and img/wiring-3d.svg (a view from
# above the gland wall). The wire numbers match the wiring table in the main README.
#
# Positions come from dimensions.py. Some are not in it and are this picture's suggestion: where the pins sit along
# each board's edge, the fuse holder, the small parts on the perfboard, and the wire paths. The routing keeps to
# the free spaces: the lane between the pack and the charger, the corridor between the pack and the perfboard,
# and the panel cable's lane along the left wall.
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dimensions as D  # noqa: E402
from render_common import IMG, RIGID, annotated_svg, load, ortho, project, render, reset  # noqa: E402

RED, BLACK, YELLOW, GREEN = (0.85, 0.15, 0.15, 1), (0.10, 0.10, 0.11, 1), (0.95, 0.78, 0.10, 1), (0.20, 0.62, 0.30, 1)
BLUE, WHITE, GREY = (0.20, 0.42, 0.92, 1), (0.96, 0.96, 0.96, 1), (0.55, 0.57, 0.60, 1)
PCB, PERF, PACK = (0.13, 0.14, 0.17, 1), (0.82, 0.70, 0.45, 1), (0.22, 0.45, 0.78, 1)
JST, METAL, PURPLE = (0.93, 0.93, 0.88, 1), (0.78, 0.80, 0.82, 1), (0.45, 0.30, 0.65, 1)


def block(x0, y0, z0, x1, y1, z1, color):
    bpy.ops.mesh.primitive_cube_add(size=1, location=((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
    o = bpy.context.object
    o.scale = (x1 - x0, y1 - y0, z1 - z0)
    o.color = color
    return o


def rod(x, y, z, length, d, color, axis='Y'):
    bpy.ops.mesh.primitive_cylinder_add(vertices=24, radius=d / 2, depth=length, location=(x, y, z),
                                        rotation=(math.pi / 2, 0, 0) if axis == 'Y' else (0, math.pi / 2, 0) if axis == 'X' else (0, 0, 0))
    o = bpy.context.object
    o.color = color
    return o


def wire(points, color, d=1.6):
    """A wire or cable through `points`, as a smooth tube of diameter d."""
    cu = bpy.data.curves.new("wire", 'CURVE')
    cu.dimensions = '3D'
    cu.bevel_depth = d / 2
    cu.bevel_resolution = 3
    cu.use_fill_caps = True
    sp = cu.splines.new('BEZIER')
    sp.bezier_points.add(len(points) - 1)
    for bp, p in zip(sp.bezier_points, points):
        bp.co = p
        bp.handle_left_type = bp.handle_right_type = 'AUTO'
    o = bpy.data.objects.new("wire", cu)
    bpy.context.scene.collection.objects.link(o)
    o.color = color
    return o


# ---- where things are (mm, the box's axes: X across, Y up from the gland wall, Z up from the floor) ----
fl = D.floor_t
pack_top = fl + D.pack[2]
cx0, cy0 = D.chx, D.cy0                                   # charger, lower-left corner
cx1, cy1 = cx0 + D.charger[0], cy0 + D.charger[1]
c_bot = fl + D.charger_pins                               # the charger's underside, on its posts
c_top = c_bot + D.board_t
dx0, dy0 = D.drx, D.dry                                   # driver
dx1, dy1 = dx0 + D.driver[0], dy0 + D.driver[1]
d_bot = fl + D.driver_pins
lx0, ly0 = D.lx0, D.ly0                                   # perfboard
lx1, ly1 = lx0 + D.logic[1], ly0 + D.logic[0]
l_top = fl + D.logic_tails + D.board_t
lane_y = (D.py + D.pd + D.rt + cy0) / 2                   # the lane between the pack's tray and the charger
corr_x = (D.px + D.pw + lx0) / 2                          # the corridor between the pack and the perfboard
pin_z = c_bot - 4                                         # where wires meet the header pins under the boards

# The charger's header, under the edge that faces the pack, in its printed order.
header = ["VBUS", "GND", "THERM", "ISET", "CE", "PGOOD", "CHG", "OUT", "GND2", "LIPO", "GND3"]
hx = {n: (cx0 + cx1) / 2 + (i - 5) * 2.54 for i, n in enumerate(header)}
hy = cy0 + 2.54
# The driver's input pins, under its right-hand edge, and its screw terminal on the left.
din = {n: dy0 + 3 + i * 2.54 for i, n in enumerate(["GND", "V+", "In", "Out"])}
dinx = dx1 - 2.54
# The XIAO + radio stack on the perfboard, USB end toward the driver. Pin rows run along Y.
xx0, xx1, xy0, xy1 = lx1 - 1 - 18, lx1 - 1, ly1 - 22, ly1 - 1
xpin = {f"D{i}": (xx0 + 1.5, xy1 - 2.5 - i * 2.54) for i in range(7)}
xpin.update({n: (xx1 - 1.5, xy1 - 2.5 - i * 2.54) for i, n in enumerate(["5V", "GND", "3V3", "D10", "D9", "D8", "D7"])})
plus_x, gnd_x = lx0 + 2.5, lx0 + 4.5                      # the two bare-wire buses, along the perfboard's left edge
bus_y0, bus_y1 = ly0 + 3, ly1 - 2
pads = {"PANEL": (lx0 + 9, ly0 + 5), "DOOR": (lx0 + 9, ly0 + 13), "DOOR GND": (lx0 + 9, ly0 + 17)}
fuse_y0, fuse_y1 = D.py + 18, D.py + 44                   # the inline fuse holder, along the corridor
strip_x, door_x = D.gland_x
outside = -D.wall - 14


def scene():
    reset()
    load("base.stl", (0.80, 0.83, 0.87, 1))
    # boards
    block(D.px + D.clear, D.py + D.clear, fl, D.px + D.pw - D.clear, D.py + D.pd - D.clear, pack_top, PACK)
    block(cx0, cy0, c_bot, cx1, cy1, c_top, PCB)
    block(cx0 - 3, cy1 - 13, c_top, cx0 + 8, cy1 - 4, c_top + 10, BLACK)          # DC jack
    block(cx0 - 1, cy0 + 8, c_top, cx0 + 7, cy0 + 17, c_top + 3.2, METAL)        # USB-C
    block(cx1 - 6, cy0 + 9, c_top, cx1 + 0.5, cy0 + 15, c_top + 5, JST)          # LIPO BATT socket
    block(cx1 - 6, cy1 - 12, c_top, cx1 + 0.5, cy1 - 6, c_top + 5, JST)          # LOAD OUT (unused)
    for n, x in hx.items():
        block(x - 0.4, hy - 0.4, pin_z - 1, x + 0.4, hy + 0.4, c_bot, METAL)
    block(dx0, dy0, d_bot, dx1, dy1, d_bot + D.board_t, PCB)
    block(dx0, dy0 + 3, d_bot + D.board_t, dx0 + 7, dy1 - 3, d_bot + D.board_t + 8, (0.15, 0.55, 0.30, 1))  # terminal
    for y in din.values():
        block(dinx - 0.4, y - 0.4, pin_z - 1, dinx + 0.4, y + 0.4, d_bot, METAL)
    block(lx0, ly0, l_top - D.board_t, lx1, ly1, l_top, PERF)
    block(xx0 - 0.5, xy0, l_top, xx1 + 0.5, xy1, l_top + 9, (0.25, 0.25, 0.28, 1))  # sockets
    block(xx0, xy0, l_top + 9, xx1, xy1, l_top + 11, PURPLE)                       # radio board
    block(xx0, xy0, l_top + 18, xx1, xy1, l_top + 19.6, PCB)                       # XIAO
    block(xx0 + 3, xy0 + 4, l_top + 19.6, xx1 - 3, xy1 - 6, l_top + 21.5, METAL)  # its shield
    block(xx0 + 5, xy1 - 3, l_top + 19.6, xx1 - 5, xy1 + 0.8, l_top + 22.8, METAL)  # its USB-C
    for i, (y, c) in enumerate([(ly0 + 5, (0.85, 0.78, 0.6, 1)), (ly0 + 9, (0.85, 0.78, 0.6, 1)),
                                (ly0 + 11, (0.85, 0.78, 0.6, 1)), (ly0 + 22, (0.85, 0.78, 0.6, 1))]):
        rod(lx0 + 15, y, l_top + 1.2, 6, 2.2, c, 'X')                              # R1, R2 (two), R3
    for y in (ly0 + 14, ly0 + 26):
        block(lx0 + 13, y - 1, l_top, lx0 + 16, y + 1, l_top + 4, (0.45, 0.62, 0.88, 1))  # C1, C2
    for x in (plus_x, gnd_x):
        wire([(x, bus_y0, l_top + 0.4), (x, bus_y1, l_top + 0.4)], GREY, 0.8)
    for x, y in pads.values():
        rod(x, y, l_top + 0.3, 0.6, 2, (0.95, 0.65, 0.2, 1), 'Z')
    # fuse holder and antenna
    rod(corr_x + 4, (fuse_y0 + fuse_y1) / 2, fl + 6, fuse_y1 - fuse_y0, 9, BLACK, 'Y')
    block(D.ix - 3.2, D.py + 4, fl + 8, D.ix - 1.2, D.py + 60, fl + 18, BLACK)
    wire([(xx1, xy0 + 2, l_top + 10), (xx1 + 3, xy0 + 2, l_top + 10), (D.ix - 2.2, D.py + 40, fl + 13)], GREY, 1.2)


def wires():
    """Every wire, numbered as in the README's wiring table. Returns {number: point to put its badge on}."""
    tags = {}
    lo = fl + 2.5           # the lane and corridor wires run low, along the floor
    # 1: LIPO -> the fuse -> the + bus
    wire([(hx["LIPO"], hy, pin_z), (hx["LIPO"], lane_y, lo), (corr_x + 4, lane_y, lo), (corr_x + 4, fuse_y1 + 1, fl + 6)], RED)
    wire([(corr_x + 4, fuse_y0 - 1, fl + 6), (corr_x + 4, D.py + 6, lo), (plus_x, D.py + 6, lo),
          (plus_x, bus_y0, l_top + 0.4)], RED)
    tags[1] = (corr_x + 4, fuse_y0 - 6, fl + 6)
    # 2: GND next to LIPO -> the ground bus
    wire([(hx["GND3"], hy, pin_z), (hx["GND3"], lane_y + 1.5, lo), (corr_x + 9, lane_y + 1.5, lo),
          (gnd_x, bus_y1 + 3, lo + 2), (gnd_x, bus_y1, l_top + 0.4)], BLACK)
    tags[2] = (corr_x + 9.5, lane_y + 1.5, lo)
    # 3: VBUS -> the PANEL pad
    wire([(hx["VBUS"], hy, pin_z), (hx["VBUS"], lane_y - 1.5, lo), (corr_x - 2, lane_y - 1.5, lo),
          (corr_x - 2, pads["PANEL"][1], lo), (pads["PANEL"][0], pads["PANEL"][1], l_top + 0.5)], YELLOW)
    tags[3] = (corr_x - 2, D.py + 30, lo)
    # 4: THERM and its GND -> the thermistor, taped on top of the pack under the lid's pocket
    bead = Vector((D.therm_x, D.therm_y, pack_top + 1.2))
    for n, dx in (("GND", -0.6), ("THERM", 0.6)):
        wire([tuple(bead + Vector((dx, 1.5, 0))), (D.therm_x + dx, D.py + D.pd - D.hold_inset, pack_top + 0.6),
              (hx[n], lane_y, pack_top - 2), (hx[n], hy, pin_z)], GREEN, 0.9)
    bpy.ops.mesh.primitive_uv_sphere_add(radius=1.6, location=bead)
    bpy.context.object.scale = (1, 1.6, 1)
    bpy.context.object.color = BLACK
    tags[4] = (D.therm_x + 6, D.therm_y + 8, pack_top + 1)
    # 5, 6: the buses -> the driver's GND and V+
    wire([(gnd_x, bus_y1, l_top + 0.4), (gnd_x + 1, ly1 + 3, lo + 2), (dinx, ly1 + 3, lo + 2), (dinx, din["GND"], pin_z)], BLACK)
    wire([(plus_x, bus_y1, l_top + 0.4), (plus_x + 1, ly1 + 4.5, lo + 3), (dinx + 2, ly1 + 4.5, lo + 3),
          (dinx + 2, din["V+"], pin_z - 1), (dinx, din["V+"], pin_z)], RED)
    tags[5] = ((gnd_x + dinx) / 2 - 6, ly1 + 3, lo + 2)
    tags[6] = ((gnd_x + dinx) / 2 + 6, ly1 + 4.5, lo + 3)
    # 7: D7 -> the driver's In, up the right-hand side
    d7x, d7y = xpin["D7"]
    wire([(d7x, d7y, l_top + 0.4), (lx1 + 2.5, d7y, l_top), (lx1 + 2.5, din["In"], pin_z), (dinx, din["In"], pin_z)], BLUE)
    tags[7] = (lx1 + 2.5, (d7y + din["In"]) / 2, l_top)
    # 8: the driver's terminal -> the strip cable, out through its grommet
    t = (dx0 + 3, (dy0 + dy1) / 2, d_bot + D.board_t + 4)
    wire([t, (dx0 - 4, (dy0 + dy1) / 2, fl + 10), (corr_x - 7, ly1, lo + 2), (strip_x, D.py, fl + 10),
          (strip_x, 2, D.gland_z), (strip_x, outside, D.gland_z), (strip_x, outside - 10, D.gland_z - 12)], BLACK, 4)
    tags[8] = (corr_x - 7, ly1 - 6, lo + 2)
    # 9: the door contact's cable -> the DOOR and DOOR GND pads
    wire([(door_x, outside - 10, D.gland_z - 12), (door_x, outside, D.gland_z), (door_x, 2, D.gland_z),
          (door_x - 3, ly0 - 2, l_top + 3), (pads["DOOR"][0] + 1, pads["DOOR"][1] + 2, l_top + 1)], WHITE, 3)
    tags[9] = (door_x, 6, D.gland_z - 2)
    # 10: the panel cable -> in through the port, along the left lane over the pack, to the DC jack
    jack_y = cy1 - 8.5
    wire([(D.port_x, outside - 10, D.port_z - 12), (D.port_x, outside, D.port_z), (D.port_x, 3, D.port_z),
          (D.hold_lane - 6, D.py + 6, pack_top + 4), (D.hold_lane - 6, D.py + D.pd, pack_top + 4),
          (D.hold_lane - 6, jack_y - 6, c_top + 5), (cx0 - 16, jack_y, c_top + 5)], BLACK, 4)
    block(cx0 - 16, jack_y - 4, c_top + 1, cx0 - 3, jack_y + 4, c_top + 9, (0.30, 0.30, 0.32, 1))   # its plug
    tags[10] = (D.hold_lane - 6, D.py + 30, pack_top + 4)
    # 11: the battery pack's lead -> the charger's LIPO BATT socket
    for dx, c in ((0, RED), (1.6, BLACK)):
        wire([(D.px + D.pw - 3 + dx, D.py + D.pd - 3, fl + 9), (D.px + D.pw + 3 + dx, D.py + D.pd + 2, fl + 9),
              (cx1 + 4 + dx, cy0 + 8, c_top + 2.5), (cx1 + 0.5 + dx * 0.3, cy0 + 12, c_top + 2.5)], c, 1.4)
    tags[11] = (D.px + D.pw + 4, D.py + D.pd + 2, fl + 9)
    # BAT+ / BAT-: short leads from under the XIAO to the buses, and the 3V3 jumper to R3
    wire([((xx0 + xx1) / 2, (xy0 + xy1) / 2, l_top + 0.4), (plus_x, (xy0 + xy1) / 2 - 2, l_top + 0.4)], RED, 1.2)
    wire([((xx0 + xx1) / 2, (xy0 + xy1) / 2 + 2, l_top + 0.4), (gnd_x, (xy0 + xy1) / 2 + 2, l_top + 0.4)], BLACK, 1.2)
    return tags


LABELS = [  # (title, subtitle, 3D anchor[, the column it goes in, if not the nearer one])
    ("Battery pack", "in its tray", (D.px + 20, D.py + 25, pack_top)),
    ("Charger", "on 8.5 mm posts", (cx0 + 20, cy0 + 25, c_top)),
    ("Panel plug in the DC jack", "", (cx0 - 10, cy1 - 8.5, c_top + 9)),
    ("Thermistor", "taped on top of the pack", (D.therm_x, D.therm_y, pack_top + 1.2)),
    ("2 A fuse", "in its inline holder", (corr_x + 4, (fuse_y0 + fuse_y1) / 2, fl + 10), "left"),
    ("MOSFET driver", "terminal faces left", (dx0 + 15, dy0 + 10, d_bot + 2)),
    ("XIAO on its radio board", "USB-C toward the driver", ((xx0 + xx1) / 2, (xy0 + xy1) / 2, l_top + 21)),
    ("Perfboard", "small parts, pads and buses", (lx0 + 12, ly0 + 8, l_top)),
    ("Antenna", "upright on the right wall", (D.ix - 2.2, D.py + 50, fl + 18)),
    ("Panel cable port", "", (D.port_x, -D.wall, D.port_z)),
    ("LED strip grommet", "", (strip_x, -D.wall, D.gland_z)),
    ("Door contact grommet", "", (door_x, -D.wall, D.gland_z)),
]


def labelled(png, out, W, H, tags, aria, with_labels=True, only=None):
    callouts = []
    if with_labels:
        pts = [(lb[0], lb[1], project(lb[2], W, H), lb[3] if len(lb) > 3 else None) for lb in LABELS]
        side = lambda p: p[3] or ("left" if p[2][0] < W / 2 else "right")
        left = sorted([p[:3] for p in pts if side(p) == "left"], key=lambda p: p[2][1])
        right = sorted([p[:3] for p in pts if side(p) == "right"], key=lambda p: p[2][1])
        n = 0
        for column, x, side in ((left, round(W * 0.20), "left"), (right, round(W * 0.80), "right")):
            gap = (H - 120) / max(len(column), 1)
            for i, (title, sub, p) in enumerate(column):
                n += 1
                callouts.append((chr(64 + n), p, (x, round(70 + gap * (i + 0.5))), side, title, sub))
    badges = [(k, project(v, W, H)) for k, v in sorted(tags.items()) if only is None or k in only]
    annotated_svg(png, out, W, H, callouts, aria, badges=badges)


def main():
    scene()
    tags = wires()
    W, H = 1400, 1000
    ortho((0, 0, 1), W, H, 1.75)
    cam = bpy.context.scene.camera        # straight down, gland wall at the bottom (as mounted), X to the right
    loc = cam.location.copy()
    cam.rotation_euler = (0, 0, 0)
    cam.location = loc
    bpy.context.view_layer.update()
    png = os.path.join(IMG, "wiring-top.png")
    render(png, W, H)
    labelled(png, os.path.join(IMG, "wiring-top.svg"), W, H, tags,
             "The wiring in the box, from above: the battery pack, charger, fuse, driver and perfboard in their places, "
             "with every wire routed and numbered as in the wiring table.")
    os.remove(png)
    W, H = 1400, 950
    ortho((-0.25, -1.0, 1.35), W, H, 1.08)
    png = os.path.join(IMG, "wiring-3d.png")
    render(png, W, H)
    labelled(png, os.path.join(IMG, "wiring-3d.svg"), W, H, tags,
             "The wiring in the box, seen from above the gland wall, with every wire numbered as in the wiring table.",
             with_labels=False, only={1, 2, 3, 8, 9, 10, 11})   # 4-7 are hidden behind the pack and the radio stack
    os.remove(png)


main()
