# Pictures of the printed parts for the README, rendered from the STLs in Blender (headless):
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/render_views.py
#
# Writes, next to this file:
#   img/print/<part>.png     each part alone, as it sits on the print bed
#   img/box-assembly.svg     the box, exploded, with numbered callouts
#   img/pack-cap.svg         the box cut through the battery pack: how the pack cap holds it down
#   img/channel-assembly.svg the LED channel, exploded, with numbered callouts
# The two SVGs carry their render inline (GitHub shows an SVG only if it is self-contained).
# Re-run it after you change the box or the channel and re-export the STLs (enclosure.py, led_channel.py).
import base64, math, os
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
STL = os.path.join(HERE, "stl")
IMG = os.path.join(HERE, "img")
RIGID = (0.55, 0.62, 0.70, 1)   # PETG or ASA
TPU = (0.93, 0.55, 0.15, 1)     # TPU 95A
WHITE = (1, 1, 0.97, 1)         # white PETG
STRIP = (1.0, 0.72, 0.2, 1)

# From dimensions.py: the gland wall is at Y=0, its outside face at -wall.
wall, box_h, port_x, port_z, gland_x = 3.2, 37, 22, 20, (76, 104)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = 'BLENDER_WORKBENCH'
    sh = s.display.shading
    sh.light = 'STUDIO'
    sh.color_type = 'OBJECT'
    sh.show_cavity = True
    sh.cavity_type = 'BOTH'
    sh.show_object_outline = True
    sh.show_specular_highlight = True
    s.render.film_transparent = True
    s.render.resolution_percentage = 100
    s.render.image_settings.compression = 100
    s.view_settings.view_transform = 'Standard'


def load(name, color, mat=Matrix()):
    bpy.ops.wm.stl_import(filepath=os.path.join(STL, name))
    o = bpy.context.selected_objects[0]
    o.data.transform(mat)
    o.color = color
    return o


def T(x=0, y=0, z=0):
    return Matrix.Translation((x, y, z))


def R(axis, deg):
    return Matrix.Rotation(math.radians(deg), 4, axis)


def render(path, w, h):
    s = bpy.context.scene
    s.render.resolution_x, s.render.resolution_y = w, h
    s.render.filepath = path
    bpy.ops.render.render(write_still=True)


def ortho(direction, w, h, margin=1.08):
    """An orthographic camera looking along `direction`, framing every mesh."""
    s = bpy.context.scene
    pts = [o.matrix_world @ Vector(c) for o in s.objects if o.type == 'MESH' for c in o.bound_box]
    ctr = sum(pts, Vector()) / len(pts)
    d = Vector(direction).normalized()
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    s.collection.objects.link(cam)
    s.camera = cam
    cam.data.type = 'ORTHO'
    cam.data.clip_end = 5000
    cam.location = ctr + d * 1000
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    bpy.context.view_layer.update()
    inv = cam.matrix_world.inverted()
    loc = [inv @ p for p in pts]
    xs = [p.x for p in loc]
    ys = [p.y for p in loc]
    cam.location = cam.matrix_world @ Vector(((max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2, 0))
    cam.data.ortho_scale = max(max(xs) - min(xs), (max(ys) - min(ys)) * w / h) * margin
    bpy.context.view_layer.update()


def perspective(location, target, lens):
    s = bpy.context.scene
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    s.collection.objects.link(cam)
    s.camera = cam
    cam.data.lens = lens
    cam.location = Vector(location)
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat('-Z', 'Y').to_euler()


SVG_STYLE = """
:root{--panel:#e6eaee;--ink:#1b2430;--muted:#566272;--badge:#1b2430;--badge-t:#f2f4f6}
@media (prefers-color-scheme: dark){:root{--panel:#18212b;--ink:#e4e9ee;--muted:#9aa7b5;--badge:#e4e9ee;--badge-t:#0f151c}}
svg{color:var(--ink);font-family:"Atkinson Hyperlegible","Segoe UI",system-ui,sans-serif}
.bg{fill:var(--panel)} .lead{stroke:var(--muted);stroke-width:1.6;fill:none}
.dot{fill:var(--ink)} .badge{fill:var(--badge)} .badge-t{stroke:none;fill:var(--badge-t);font-size:15px;font-weight:700;text-anchor:middle}
text{fill:currentColor;font-size:16px;paint-order:stroke;stroke:var(--panel);stroke-width:5px;stroke-linejoin:round} .small{font-size:13.5px;fill:var(--muted)} .bold{font-weight:700}
"""


def annotated_svg(png, out, w, h, callouts, label, notes=()):
    """Wrap a render in an SVG with numbered callouts.
    callouts: (n, point on the part, where the badge sits, "left" or "right" of the badge for the text, title, subtitle)."""
    with open(png, "rb") as f:
        data = base64.b64encode(f.read()).decode()
    parts = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img" aria-label="{label}">',
             f"<style>{SVG_STYLE}</style>",
             f'<rect class="bg" width="{w}" height="{h}" rx="12"/>',
             f'<image href="data:image/png;base64,{data}" x="0" y="0" width="{w}" height="{h}"/>']
    for n, (px, py), (tx, ty), side, title, sub in callouts:
        anchor = "end" if side == "left" else "start"
        dx = -18 if side == "left" else 18
        parts.append(f'<path class="lead" d="M{tx} {ty} L{px} {py}"/><circle class="dot" cx="{px}" cy="{py}" r="3.5"/>')
        parts.append(f'<circle class="badge" cx="{tx}" cy="{ty}" r="13"/><text class="badge-t" x="{tx}" y="{ty + 5}">{n}</text>')
        parts.append(f'<text class="bold" x="{tx + dx}" y="{ty - 1}" text-anchor="{anchor}">{title}</text>')
        if sub:
            parts.append(f'<text class="small" x="{tx + dx}" y="{ty + 16}" text-anchor="{anchor}">{sub}</text>')
    for x, y, text in notes:
        parts.append(f'<text class="small" x="{x}" y="{y}" text-anchor="end">{text}</text>')
    parts.append("</svg>")
    with open(out, "w") as f:
        f.write("\n".join(parts) + "\n")


os.makedirs(os.path.join(IMG, "print"), exist_ok=True)

# ---- 1. each part alone, as it sits on the print bed ----
parts = {"fit_coupon": RIGID, "base": RIGID, "lid": RIGID, "pack_cap": RIGID, "plate": RIGID,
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
load("gasket_TPU.stl", TPU, T(z=box_h + 35))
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
    (1, at(0.40, 0.155), at(0.10, 0.08), "right", "Lid", "M3 x 12 screws through its corners"),
    (2, at(0.193, 0.345), at(0.06, 0.25), "right", "Lid gasket", "pressed into the lid's groove"),
    (3, at(0.21, 0.59), at(0.06, 0.70), "right", "Base", "heat-set inserts in the 4 corner lugs"),
    (4, at(0.486, 0.78), at(0.30, 0.83), "left", "Panel port gasket", "flat, against the wall"),
    (5, at(0.54, 0.855), at(0.36, 0.93), "left", "Port plate", "4 x M3 x 16 into the bosses"),
    (6, at(0.643, 0.918), at(0.74, 0.96), "right", "Panel cable grommet", "slit, fills the plate's slot"),
    (7, at(0.707, 0.75), at(0.80, 0.84), "right", "LED strip grommet", "8 mm hole, 4 mm cable"),
    (8, at(0.79, 0.72), at(0.86, 0.50), "left", "Door contact grommet", "7 mm hole, 3 mm cable"),
], "The electronics box exploded: the lid and its gasket above the base; in front of the gland wall, the panel port's "
   "flat gasket, its plate and the slit cable grommet, and the two snap-in grommets for the LED strip and door cables.",
   [(W - 16, 28, "The wall with the holes is the gland wall."),
    (W - 16, 46, "It faces DOWN once the box is mounted.")])
os.remove(png)

# ---- 3. the pack cap: the box cut through the battery pack, lid on ----
import sys
sys.path.insert(0, HERE)
import dimensions as D
reset()
cut_y = D.py + D.pd / 2
lid_on = T(z=box_h) @ unflip
cap_top = D.h - D.cap_foam_gap
cap_on = T(z=cap_top) @ R('X', 180)      # pack_cap.stl is flipped for printing: put it back on the pack
parts3 = [load("base.stl", RIGID), load("lid.stl", RIGID, lid_on), load("pack_cap.stl", (0.93, 0.93, 0.90, 1), cap_on)]
bpy.ops.mesh.primitive_cube_add(size=1)
pack = bpy.context.object
pack.scale = D.pack
pack.location = (D.px + D.pw / 2, D.py + D.pd / 2, D.floor_t + D.pack[2] / 2)
pack.color = (0.20, 0.45, 0.80, 1)
bpy.ops.mesh.primitive_cube_add(size=1)
foam = bpy.context.object
foam.scale = (D.px + D.pw - D.cap_lane, D.pd + 2 * D.cap_rib, D.cap_foam_gap)
foam.location = ((D.cap_lane + D.px + D.pw) / 2, D.py + D.pd / 2, cap_top + D.cap_foam_gap / 2)
foam.color = (0.20, 0.20, 0.22, 1)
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
png = os.path.join(IMG, "pack-cap.png")
render(png, W, H)
annotated_svg(png, os.path.join(IMG, "pack-cap.svg"), W, H, [
    (1, at(0.50, 0.31), at(0.42, 0.08), "right", "Lid", "as printed, no changes"),
    (2, at(0.33, 0.47), at(0.66, 0.10), "right", "Pack cap", "its ribs rest on the pack"),
    (3, at(0.42, 0.365), at(0.26, 0.90), "left", "Foam pad, 3 mm", "on the cap's top, squeezed by the lid"),
    (4, at(0.45, 0.63), at(0.62, 0.90), "right", "Battery pack", "in its tray on the floor"),
    (5, at(0.19, 0.44), at(0.05, 0.08), "right", "Panel cable lane", ""),
], "The box cut through the battery pack: a printed cap rests on the pack, and the lid presses on it through a "
   "foam pad, so the pack stays in its tray whichever way the box is mounted. A lane on the left stays free for the panel cable.")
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
