# Pictures of the printed parts for the README, rendered from the STLs in Blender (headless):
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/render_views.py
#
# Writes, next to this file:
#   img/print/<part>.png     each part alone, as it sits on the print bed
#   img/box-assembly.svg     the box, exploded, with numbered callouts
#   img/pack-hold.svg        the box cut through the battery pack: how the lid holds it down
#   img/channel-assembly.svg the LED channel, exploded, with numbered callouts
# The two SVGs carry their render inline (GitHub shows an SVG only if it is self-contained).
# Re-run it after you change the box or the channel and re-export the STLs (enclosure.py, led_channel.py).
import math, os, sys
import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_common import *  # noqa: E402,F403

# From dimensions.py: the gland wall is at Y=0, its outside face at -wall.
wall, box_h, port_x, port_z, gland_x = 3.2, 37, 22, 20, (76, 104)


os.makedirs(os.path.join(IMG, "print"), exist_ok=True)

# ---- 1. each part alone, as it sits on the print bed ----
parts = {"fit_coupon": RIGID, "base": RIGID, "lid": RIGID, "plate": RIGID,
         "gasket_TPU": TPU, "port_gasket_TPU": TPU, "grommet_TPU": TPU, "strip_grommet_TPU": TPU, "door_grommet_TPU": TPU,
         "led_channel_body": WHITE, "led_channel_lid": WHITE, "led_channel_cap": WHITE, "led_channel_cap_cable": WHITE}
for name, color in parts.items():
    reset()
    load(name + ".stl", color)
    long_part = name in ("led_channel_body", "led_channel_lid")
    ortho((-0.5, -1.6, 1.4) if long_part else (-1, -1.4, 1.6), 480, 340)
    render(os.path.join(IMG, "print", name + ".png"), 480, 340)

# ---- 2. the box, exploded: lid and gasket above, the port stack and grommets out in front of the gland wall ----
reset()
load("base.stl", RIGID)
# lid.stl is flipped for printing, (x, -y, 3 - z) of the lid as fitted: undo that, then lift it.
unflip = Matrix(((1, 0, 0, 0), (0, -1, 0, 0), (0, 0, -1, 3), (0, 0, 0, 1)))
load("lid.stl", RIGID, T(z=box_h + 70) @ unflip)
import dimensions as D
g_top = D.gasket_bead[1] + D.gasket_t               # the gasket as fitted: (x, y, z) -> (x, -y, g_top - z)
g_fit = Matrix(((1, 0, 0, 0), (0, -1, 0, 0), (0, 0, -1, g_top), (0, 0, 0, 1)))
load("gasket_TPU.stl", TPU, T(z=box_h + 35) @ g_fit)
facing_out = R('X', 90)    # a flat part's thickness (+Z) now points out of the gland wall (-Y)
facing_in = R('X', -90)    # a grommet's body (+Z) now points into the wall, flange outside
load("port_gasket_TPU.stl", TPU, T(port_x, -wall - 30, port_z) @ facing_out)
load("plate.stl", RIGID, T(port_x, -wall - 55, port_z) @ facing_out)
load("grommet_TPU.stl", TPU, T(port_x, -wall - 95, port_z) @ facing_in)
load("strip_grommet_TPU.stl", TPU, T(gland_x[0], -wall - 40, port_z) @ facing_in)
load("door_grommet_TPU.stl", TPU, T(gland_x[1], -wall - 40, port_z) @ facing_in)
W, H = 1000, 786
ortho((-0.9, -1.5, 1.0), W, H, 1.04)
png = os.path.join(IMG, "box-assembly.png")
render(png, W, H)

# Callout points are fractions of the picture (measured on the render): re-check them if the view changes.
def at(fx, fy):
    return (round(fx * W), round(fy * H))

annotated_svg(png, os.path.join(IMG, "box-assembly.svg"), W, H, [
    (1, at(0.40, 0.155), at(0.10, 0.08), "right", "Lid", "M3 x 8 screws through its corners"),
    (2, at(0.193, 0.345), at(0.06, 0.25), "right", "Lid gasket", "wraps over the rim"),
    (3, at(0.21, 0.59), at(0.06, 0.70), "right", "Base", "heat-set inserts in the 4 corner lugs"),
    (4, at(0.486, 0.78), at(0.30, 0.83), "left", "Panel port gasket", "flat, against the wall"),
    (5, at(0.54, 0.855), at(0.36, 0.93), "left", "Port plate", "4 x M3 x 16 into the bosses"),
    (6, at(0.643, 0.918), at(0.74, 0.96), "right", "Panel cable grommet", "slit, fills the plate's slot"),
    (7, at(0.707, 0.75), at(0.80, 0.84), "right", "LED strip grommet", "8 mm hole, 4 mm cable"),
    (8, at(0.79, 0.72), at(0.86, 0.50), "left", "Door contact grommet", "7 mm hole, 3 mm cable"),
], "The electronics box exploded: the lid and its gasket above the base; in front of the gland wall, the panel port's "
   "flat gasket, its plate and the slit cable grommet, and the two snap-in grommets for the LED strip and door cables.",
   [(W - 16, 28, "Mounted, the lid faces the ground"),
    (W - 16, 46, "and the gland wall (with the holes) faces sideways.")])
os.remove(png)

# ---- 3. the pack hold-down: the box cut through the battery pack, lid on ----
import dimensions as D
reset()
cut_y = D.therm_y                 # through the thermistor's pocket
lid_on = T(z=box_h + g_top) @ unflip                 # the lid sits on the gasket
parts3 = [load("base.stl", RIGID), load("lid.stl", RIGID, lid_on), load("gasket_TPU.stl", TPU, T(z=box_h) @ g_fit)]
bpy.ops.mesh.primitive_cube_add(size=1)
pack = bpy.context.object
pack.scale = D.pack
pack.location = (D.px + D.pw / 2, D.py + D.pd / 2, D.floor_t + D.pack[2] / 2)
pack.color = (0.20, 0.45, 0.80, 1)
bpy.ops.mesh.primitive_cube_add(size=1)
foam = bpy.context.object
x0, x1 = D.hold_lane, D.px + D.pw - D.hold_inset
gap = D.hold_gap + g_top
foam.scale = (x1 - x0, D.pd - 2 * D.hold_inset, gap)
foam.location = ((x0 + x1) / 2, D.py + D.pd / 2, D.floor_t + D.pack[2] + gap / 2)
foam.color = (0.20, 0.20, 0.22, 1)
notch = foam.modifiers.new("notch", "BOOLEAN")        # the foam is cut away round the thermistor, like the platform
bpy.ops.mesh.primitive_cube_add(size=1, location=(D.therm_x, D.therm_y + 10, foam.location.z))
hole = bpy.context.object
hole.scale = (D.therm_pocket[0], D.therm_pocket[1] + 20, 10)
notch.operation, notch.object, notch.solver = "DIFFERENCE", hole, "MANIFOLD"
bpy.context.view_layer.objects.active = foam
bpy.ops.object.modifier_apply(modifier="notch")
bpy.data.objects.remove(hole)
bpy.ops.mesh.primitive_uv_sphere_add(radius=D.therm_d / 2, location=(D.therm_x, D.therm_y + 1, D.floor_t + D.pack[2] + D.therm_d / 2))
bead = bpy.context.object
bead.scale = (0.8, 1.5, 1)
bead.color = (0.08, 0.08, 0.09, 1)
for o in parts3 + [pack, foam]:
    m = o.modifiers.new("cut", "BOOLEAN")
    bpy.ops.mesh.primitive_cube_add(size=1, location=(65, cut_y - 250, 20))
    knife = bpy.context.object
    knife.scale = (500, 500, 500)
    m.operation, m.object, m.solver = "DIFFERENCE", knife, "MANIFOLD"
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier="cut")
    bpy.data.objects.remove(knife)
W, H = 1000, 520
ortho((-0.12, -1.0, 0.10), W, H, 1.04)
png = os.path.join(IMG, "pack-hold.png")
render(png, W, H)
annotated_svg(png, os.path.join(IMG, "pack-hold.svg"), W, H, [
    (1, at(0.50, 0.31), at(0.42, 0.08), "right", "Lid", ""),
    (2, at(0.237, 0.40), at(0.66, 0.10), "right", "Platform under the lid", f"flat face {gap:.1f} mm above the pack"),
    (3, at(0.42, 0.50), at(0.33, 0.90), "right", "Foam pad, 5 mm", f"on the platform, squeezed to about {gap - 0.5:.1f} mm"),
    (4, at(0.45, 0.63), at(0.66, 0.90), "right", "Battery pack", "in its tray on the floor"),
    (5, at(0.19, 0.44), at(0.05, 0.08), "right", "Panel cable lane", ""),
    (6, project((D.therm_x, D.therm_y, D.floor_t + D.pack[2] + D.therm_d * 0.7), W, H), at(0.05, 0.90), "right",
     "Thermistor", "in its pocket in the platform"),
], "The box cut through the battery pack and the thermistor: a platform under the lid presses a foam pad onto the pack, so it stays in its "
   "tray whichever way the box is mounted. A pocket in the platform leaves room for the thermistor taped on top of the "
   "pack, and a lane on the left stays free for the panel cable.")
os.remove(png)

# ---- 4. the LED channel, exploded at its cable end ----
reset()
load("led_channel_body.stl", WHITE)
load("led_channel_lid.stl", WHITE, T(-60, 0, 9))
load("led_channel_cap_cable.stl", WHITE, T(-95, 0, 0))
bpy.ops.mesh.primitive_cube_add(size=1, location=(120, 0, 2.6))
strip = bpy.context.object
strip.scale = (240, 8, 1.2)
strip.color = STRIP
perspective((-210, -120, 95), (-35, 0, 4), 40)
W, H = 1000, 500
png = os.path.join(IMG, "channel-assembly.png")
render(png, W, H)
annotated_svg(png, os.path.join(IMG, "channel-assembly.svg"), W, H, [
    (1, at(0.79, 0.21), at(0.62, 0.10), "left", "Body", "screwed down through its floor"),
    (2, at(0.59, 0.41), at(0.70, 0.62), "right", "LED strip", "stuck to the floor, over the screw heads"),
    (3, at(0.43, 0.52), at(0.30, 0.36), "left", "Diffuser lid", "slides in from the open end"),
    (4, at(0.30, 0.73), at(0.16, 0.90), "right", "End cap", "the one with a hole for the strip's cable"),
], "The LED channel exploded at its cable end: the strip on the body's floor, the diffuser lid sliding in from the end, "
   "and the end cap with a cable hole.")
os.remove(png)
