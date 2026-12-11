# Printable LED strip channel for the Little Free Library, built in Blender (headless):
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/led_channel.py
#
# Writes stl/led_channel_{body,lid,cap,cap_cable}.stl next to this file. It is a shallow U-channel,
# a slide-in 1 mm diffuser lid, and two end caps (one solid, one with a cable hole). Print the body
# floor-down and the lid flat, in white PETG (the thin lid is the diffuser).
#
# Mounting: there are no side flanges. Countersunk screw holes go through the floor, directly under
# the strip, so the whole channel is only outer_w wide. Screw heads sit flush under the strip.
# Axes: X along the channel, Y across it (centred), Z up. Millimetres.
import bpy, bmesh, os
from mathutils import Vector

length = 240            # one printable piece; print several and butt them with silicone
inner_w = 10            # inside width (the strip is 8 mm)
height = 8              # outside height
wall = 1.6
floor_t = 2.0           # thick enough to countersink a screw head
lid_t = 1.0
lid_clear = 0.15
groove_depth = 0.8      # how far the lid slides into each wall
lip = 1.2               # wall left above the lid groove, holding the lid down
screw_d = 3.2
screw_head_d = 6.0      # countersink; stays under the strip's 8 mm width
screw_every = 100
cable_d = 4.2           # the cap's cable hole, for 2-core cable up to 3-3.5 mm
cap_len = 6
cap_flange = 2

outer_w = inner_w + 2 * wall
groove_h = lid_t + 2 * lid_clear
groove_top = height - lip
groove_bot = groove_top - groove_h
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl")


def clear():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete()


def to_obj(bm, name):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    return ob


def extrude_profile(pts, name):
    """pts: (y, z) outline, extruded along +X by `length`."""
    bm = bmesh.new()
    vs = [bm.verts.new((0, y, z)) for y, z in pts]
    face = bm.faces.new(vs)
    ret = bmesh.ops.extrude_face_region(bm, geom=[face])
    verts = [v for v in ret["geom"] if isinstance(v, bmesh.types.BMVert)]
    bmesh.ops.translate(bm, vec=(length, 0, 0), verts=verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return to_obj(bm, name)


def box(x0, x1, y0, y1, z0, z1, name="box"):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        v.co = Vector((x1 if v.co.x > 0 else x0, y1 if v.co.y > 0 else y0, z1 if v.co.z > 0 else z0))
    return to_obj(bm, name)


def cyl(x, y, z0, z1, d, d2=None, name="cyl"):
    """Vertical cone/cylinder from z0 (diameter d) to z1 (diameter d2)."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=48, radius1=d / 2,
                          radius2=(d2 if d2 else d) / 2, depth=abs(z1 - z0))
    ob = to_obj(bm, name)
    ob.location = (x, y, (z0 + z1) / 2)
    bpy.context.view_layer.update()
    return ob


def cyl_x(x0, x1, z, d, name="cylx"):
    """Cylinder along X from x0 to x1 at height z, on the centreline."""
    ob = cyl(0, 0, -(x1 - x0) / 2, (x1 - x0) / 2, d, name=name)
    ob.rotation_euler = (0, 1.5707963, 0)
    ob.location = ((x0 + x1) / 2, 0, z)
    bpy.context.view_layer.update()
    return ob


def boolean(a, b, op):
    m = a.modifiers.new("b", "BOOLEAN")
    m.operation, m.object, m.solver = op, b, "EXACT"
    bpy.context.view_layer.objects.active = a
    bpy.ops.object.modifier_apply(modifier=m.name)
    bpy.data.objects.remove(b)
    return a


def export(ob, name):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(out, "led_channel_%s.stl" % name)
    bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True)
    bpy.data.objects.remove(ob)
    print("wrote", path)


def body():
    h, w, g = outer_w / 2, inner_w / 2, inner_w / 2 + groove_depth
    right = [(-h, 0), (h, 0), (h, height), (w, height), (w, groove_top), (g, groove_top),
             (g, groove_bot), (w, groove_bot), (w, floor_t)]
    left = [(-y, z) for y, z in reversed(right[3:])]   # mirror of the inner wall, walking back down
    ob = extrude_profile(right + left + [(-h, height)], "body")
    n = max(2, length // screw_every + 1)
    for i in range(n):
        x = 6 + i * (length - 12) / (n - 1)
        boolean(ob, cyl(x, 0, -1, floor_t + 1, screw_d), "DIFFERENCE")
        # countersink, flush with the floor's top face
        boolean(ob, cyl(x, 0, floor_t - 1.6, floor_t + 0.01, screw_d, screw_head_d, name="cs"), "DIFFERENCE")
    return ob


def lid():
    w = inner_w + 2 * groove_depth - 2 * lid_clear
    return box(0, length - 0.4, -w / 2, w / 2, 0, lid_t, "lid")


def cap(hole):
    plug = box(0, cap_len, -inner_w / 2, inner_w / 2, floor_t, groove_top, "plug")
    gw = inner_w + 2 * groove_depth - 0.3
    boolean(plug, box(0, cap_len, -gw / 2, gw / 2, groove_bot + 0.1, groove_bot + groove_h - 0.1), "UNION")
    boolean(plug, box(-cap_flange, 0, -outer_w / 2, outer_w / 2, 0, height), "UNION")
    if hole:
        boolean(plug, cyl_x(-cap_flange - 0.5, cap_len + 0.5, floor_t + cable_d / 2 + 0.1, cable_d), "DIFFERENCE")
    return plug


clear()
os.makedirs(out, exist_ok=True)
export(body(), "body")
export(lid(), "lid")
export(cap(False), "cap")
export(cap(True), "cap_cable")
