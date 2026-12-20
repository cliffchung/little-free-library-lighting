# Shared helpers for the Blender pictures (render_views.py, render_wiring.py): a Workbench scene, STL loading,
# cameras, and an SVG wrapper that puts numbered callouts over a render.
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
.wire{stroke:var(--panel);stroke-width:2.5}
"""


def project(point, w, h):
    """Where a 3D point lands in a w x h render from the scene's camera, in pixels from the top left."""
    from bpy_extras.object_utils import world_to_camera_view
    s = bpy.context.scene
    c = world_to_camera_view(s, s.camera, Vector(point))
    return (round(c.x * w), round((1 - c.y) * h))


def annotated_svg(png, out, w, h, callouts, label, notes=(), badges=()):
    """Wrap a render in an SVG with numbered callouts.
    callouts: (n, point on the part, where the badge sits, "left" or "right" of the badge for the text, title, subtitle).
    badges: (n, point): a numbered badge sitting right on the picture, with no label (wire numbers)."""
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
    for n, (bx_, by_) in badges:
        parts.append(f'<circle class="badge wire" cx="{bx_}" cy="{by_}" r="12"/><text class="badge-t" x="{bx_}" y="{by_ + 5}">{n}</text>')
    for x, y, text in notes:
        parts.append(f'<text class="small" x="{x}" y="{y}" text-anchor="end">{text}</text>')
    parts.append("</svg>")
    with open(out, "w") as f:
        f.write("\n".join(parts) + "\n")


