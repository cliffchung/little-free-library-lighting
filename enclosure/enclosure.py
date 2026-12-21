# The electronics box for the Little Free Library, built in Blender (headless):
#
#   /Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/enclosure.py [-- part ...]
#
# Writes stl/<part>.stl next to this file, for every part or only the ones named after `--`:
# base, lid, gasket, coupon, plate, port_gasket, grommet, strip_grommet, door_grommet.
# Every size is in dimensions.py. Each part is a union of simple solids minus a set of cuts.
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dimensions import *  # noqa: E402,F401,F403

OUT = os.path.join(HERE, "stl")
e = 0.1


# ---- solids ----
def mesh(bm, name="solid"):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def prism(outline, z0, hh, mat=Matrix()):
    """Extrude a 2D outline (counter-clockwise (x, y) points) from z0 up by hh, then transform by mat."""
    bm = bmesh.new()
    face = bm.faces.new([bm.verts.new((x, y, z0)) for x, y in outline])
    ret = bmesh.ops.extrude_face_region(bm, geom=[face])
    bmesh.ops.translate(bm, vec=(0, 0, hh), verts=[v for v in ret["geom"] if isinstance(v, bmesh.types.BMVert)])
    bmesh.ops.transform(bm, matrix=mat, verts=bm.verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return mesh(bm)


def circle(d, n, x=0, y=0):
    return [(x + d / 2 * math.cos(2 * math.pi * i / n), y + d / 2 * math.sin(2 * math.pi * i / n)) for i in range(n)]


def roundrect(w, hh, r, n=32):
    """A w x hh rectangle, centred, with corners rounded to r (n segments per full circle)."""
    pts = []
    q = n // 4
    for cx, cy, a0 in ((w / 2 - r, -hh / 2 + r, -90), (w / 2 - r, hh / 2 - r, 0),
                       (-w / 2 + r, hh / 2 - r, 90), (-w / 2 + r, -hh / 2 + r, 180)):
        for i in range(q + 1):
            a = math.radians(a0 + 90 * i / q)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts


def bx(x, y, z, sx, sy, sz):
    return prism([(x, y), (x + sx, y), (x + sx, y + sy), (x, y + sy)], z, sz)


def cz(x, y, z0, d, hh, n=48):
    """A vertical cylinder at (x, y), from z0 up by hh."""
    return prism(circle(d, n, x, y), z0, hh)


def cy(x, z, y0, d, hh, n=48):
    """A cylinder along +Y at (x, z), from y0 for hh."""
    return prism(circle(d, n), 0, hh, Matrix.Translation((x, y0, z)) @ Matrix.Rotation(math.radians(-90), 4, 'X'))


def cone(d1, d2, z0, hh, n=48):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=n, radius1=d1 / 2, radius2=d2 / 2, depth=hh)
    bmesh.ops.translate(bm, vec=(0, 0, z0 + hh / 2), verts=bm.verts)
    return mesh(bm)


def ring(outer, inner, z0, hh, holes=()):
    """Extrude an outline minus an inner outline and holes, from z0 up by hh."""
    return solid([prism(outer, z0, hh)], [prism(inner, z0 - e, hh + 2 * e)] + [prism(c, z0 - e, hh + 2 * e) for c in holes])


def solid(adds, cuts=()):
    """The union of `adds` minus every solid in `cuts`, as one mesh. Consumes its inputs."""
    adds, cuts = list(adds), list(cuts)
    base = adds.pop(0)
    for operands, op in ((adds, "UNION"), (cuts, "DIFFERENCE")):
        if not operands:
            continue
        coll = bpy.data.collections.new("ops")
        for ob in operands:
            for c in ob.users_collection:
                c.objects.unlink(ob)
            coll.objects.link(ob)
        m = base.modifiers.new("b", "BOOLEAN")
        m.operation, m.operand_type, m.collection, m.solver = op, "COLLECTION", coll, "MANIFOLD"
        bpy.context.view_layer.objects.active = base
        bpy.ops.object.modifier_apply(modifier=m.name)
        for ob in operands:
            bpy.data.objects.remove(ob)
        bpy.data.collections.remove(coll)
    return base


# ---- pieces shared by the base and the coupon ----
def lug_body(hh):
    out = []
    for lx, ly in lugs:
        cx_, cy_ = (0 if lx < 0 else ix), (0 if ly < 0 else iy)
        out.append(cz(lx, ly, 0, lug, hh))
        out.append(bx(min(lx, cx_), min(ly, cy_), 0, abs(lx - cx_), abs(ly - cy_), hh))
    return out


def pocket(x0, y0, w, d, tall, z0, corners):
    """Small corner clips positioning a board: each is two bars sharing the corner square."""
    W, D, X, Y = w + 2 * clear, d + 2 * clear, x0 - clear, y0 - clear
    t, arm = 1.6, bracket_arm
    out = []
    for sx, sy in corners:
        cx_, cy_ = X + sx * W, Y + sy * D
        out.append(bx(cx_ - arm if sx else cx_ - t, cy_ if sy else cy_ - t, z0, arm + t, t, tall))
        out.append(bx(cx_ if sx else cx_ - t, cy_ - arm if sy else cy_ - t, z0, t, arm + t, tall))
    return out


def posts(x0, y0, lift, holes, z0, d=hole_post_d):
    return [cz(x0 + hx, y0 + hy, z0, d, lift, 32) for hx, hy in holes]


def pilots(x0, y0, lift, holes, z0, dia=pilot_d, depth=pilot_depth):
    """Blind pilot holes: they stop inside the posts, so the floor stays sealed."""
    return [cz(x0 + hx, y0 + hy, z0 + lift - depth, dia, depth + e, 24) for hx, hy in holes]


def corner_pads(x0, y0, w, d, lift, corners, z0):
    return [bx(x0 - clear + cx_ * (w + 2 * clear - pad), y0 - clear + cy_ * (d + 2 * clear - pad), z0, pad, pad, lift)
            for cx_, cy_ in corners]


def tray(z0, rim):
    """The battery tray: a low rim OUTSIDE the pack, open at the +X end and along +Y near the wire corner."""
    return solid([bx(px - rt, py - rt, z0, pw + 2 * rt, pd + 2 * rt, rim)], [
        bx(px, py, z0 - e, pw, pd, rim + 1),
        bx(px + pw - e, py + 10, z0 - e, rt + 2 * e, pd + rt - 10 + e, rim + 1),
        bx(px + pw - wire_len, py + pd - e, z0 - e, wire_len + rt + e, rt + 2 * e, rim + 1)])


def boards(z0):
    """Clips, posts and rest pads for the charger, the driver and the perfboard; and their pilot holes."""
    adds = (pocket(chx, cy0, charger[0], charger[1], bt(charger_pins), z0, charger_bracket_corners)
            + posts(chx, cy0, charger_pins, charger_holes, z0)
            + pocket(drx, dry, driver[0], driver[1], bt(driver_pins), z0, driver_bracket_corners)
            + posts(drx, dry, driver_pins, driver_holes, z0)
            + corner_pads(drx, dry, driver[0], driver[1], driver_pins, driver_pad_corners, z0)
            + pocket(lx0, ly0, logic[1], logic[0], bt(logic_tails), z0, logic_bracket_corners)
            + posts(lx0, ly0, logic_tails, logic_holes, z0, logic_post_d)
            + corner_pads(lx0, ly0, logic[1], logic[0], logic_tails, logic_pad_corners, z0))
    cuts = (pilots(chx, cy0, charger_pins, charger_holes, z0)
            + pilots(drx, dry, driver_pins, driver_holes, z0)
            + pilots(lx0, ly0, logic_tails, logic_holes, z0, logic_pilot_d, logic_pilot_depth))
    return adds, cuts


def screw_corners():
    return [(port_x + sx * plate_screw[0], port_z + sy * plate_screw[1]) for sx in (-1, 1) for sy in (-1, 1)]


# ---- the parts ----
def base():
    shell = solid([bx(-wall, -wall, 0, ox, oy, h)], [bx(0, 0, floor_t, ix, iy, h)])
    adds = [shell] + lug_body(h) + [bx(ex - ear / 2, oy / 2 - wall - 11, 0, ear, 22, 4) for ex in ears_x]
    adds += [cy(x, z, -e, boss_d, boss_len + e) for x, z in screw_corners()]   # bosses for the port's inserts
    adds.append(tray(floor_t, 12))
    board_adds, board_cuts = boards(floor_t)
    adds += board_adds
    cuts = [cz(lx, ly, h - insert_depth, insert_d, insert_depth + e) for lx, ly in lugs]
    for ex in ears_x:
        cuts += [cz(ex, oy / 2 - wall, -e, 4.6, 4.4), cz(ex, oy / 2 - wall, 1.6, 9, 3)]
    cuts += [cy(gx, gland_z, -wall - e, gd, wall + 0.3) for gx, gd in zip(gland_x, gland_d)]
    cuts += board_cuts
    # the port opening, and the screw and insert holes at its four corners
    cuts.append(prism(roundrect(port_w, port_h, 3), 0, wall + 2 * e,
                      Matrix.Translation((port_x, -wall - e, port_z)) @ Matrix.Rotation(math.radians(-90), 4, 'X')))
    for x, z in screw_corners():
        cuts += [cy(x, z, -wall - e, screw_d, wall + 3, 32), cy(x, z, boss_len - insert_depth, insert_d, insert_depth + e, 32)]
    if weep_hole:
        cuts.append(cy(ix - 8, floor_t + 2, -wall - e, 2, wall + 0.3, 24))
    return solid(adds, cuts)


def pack_hold():
    """A solid platform hanging under the lid (z < 0 is inside the box): its flat face stops hold_gap above the pack,
    and a foam pad on it presses on the pack's whole top. Notched at the pack's wire corner, and clear of the panel
    cable's lane along the left wall. The slicer fills it with ordinary infill."""
    rib_h = h - (floor_t + pack[2]) - hold_gap
    x0, x1 = hold_lane, px + pw - hold_inset
    y0, y1 = py + hold_inset, py + pd - hold_inset
    xw, yw = px + pw - wire_len, py + pd - wire_len     # where the tray's wire-corner opening starts
    return [bx(x0, y0, -rib_h, x1 - x0, yw - y0, rib_h + e),     # the full width, up to the wire corner
            bx(x0, y0, -rib_h, xw - x0, y1 - y0, rib_h + e)]     # the full depth, left of the wire corner


def therm_cut():
    """The cut in the platform's face for the thermistor: a pocket for its bead and a channel for its legs to the
    platform's back edge. Deep enough that the bead, lying on the pack, clears the platform by 1 mm."""
    rib_h = h - (floor_t + pack[2]) - hold_gap
    depth = therm_d + 1 - hold_gap
    z0 = -rib_h - e
    pw_, pl = therm_pocket
    back = py + pd - hold_inset
    return [bx(therm_x - pw_ / 2, therm_y - pl / 2, z0, pw_, pl, depth + e),
            bx(therm_x - therm_slot / 2, therm_y, z0, therm_slot, back - therm_y + 1, depth + e)]


def lid():
    """The lid as fitted: z = 0 is its underside, sitting on the box's rim."""
    m = wall / 2
    adds = [bx(-wall, -wall, 0, ox, oy, lid_t)] + lug_body(lid_t) + pack_hold()
    cuts = []
    for lx, ly in lugs:
        cuts += [cz(lx, ly, -e, screw_d, lid_t + 2 * e, 32), cz(lx, ly, lid_t - 1.8, 6.4, 2, 32)]
    groove = solid([bx(-m - groove_w / 2, -m - groove_w / 2, -e, ix + 2 * m + groove_w, iy + 2 * m + groove_w, groove_d + e)],
                   [bx(-m + groove_w / 2, -m + groove_w / 2, -2 * e, ix + 2 * m - groove_w, iy + 2 * m - groove_w, groove_d + 3 * e)])
    cuts.append(groove)
    cuts += therm_cut()
    cuts.append(cz(lid_drain[0], lid_drain[1], -e, lid_drain_d, lid_t + 2 * e, 24))   # the drain: the lid is the box's low side
    ob = solid(adds, cuts)
    # Flip it for printing, groove and platform up: (x, y, z) -> (x, -y, lid_t - z)
    ob.data.transform(Matrix.Translation((0, 0, lid_t)) @ Matrix.Rotation(math.pi, 4, 'X'))
    return ob


def skirt_bar(profile, length, place, w0=0.0):
    """A straight skirt: `profile` is its cross-section as (u, z) points, u measured away from the wall's face, swept
    along the wall for `length` from w0. `place(u, w)` gives the world (x, y) of a point u from the wall, w along it."""
    bm = bmesh.new()
    rings = []
    for w in (w0, w0 + length):
        rings.append([bm.verts.new((*place(u, w), z)) for u, z in profile])
    n = len(profile)
    bm.faces.new(rings[0])
    bm.faces.new(list(reversed(rings[1])))
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([rings[0][j], rings[0][i], rings[1][i], rings[1][j]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("skirt")
    bm.to_mesh(me)
    ob = bpy.data.objects.new("skirt", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def gasket():
    """The lid's gasket, wrapping over the base's rim. Built as fitted (z = 0 is the wall's top), then flipped to print
    with the lid's side on the bed and the bead and skirts standing up."""
    t, (bw, bh), sk, g = gasket_t, gasket_bead, gasket_skirt, gasket_grip
    d_in, d_out = gasket_drop
    top = bh + t
    m = wall / 2

    def ring(x0, y0, x1, y1, inset, z0, hh):
        return solid([bx(x0, y0, z0, x1 - x0, y1 - y0, hh)],
                     [bx(x0 + inset, y0 + inset, z0 - 1, x1 - x0 - 2 * inset, y1 - y0 - 2 * inset, hh + 2)])
    # the web, the lid's outline; on the lugs it is solid down to the lug's top (as tall as the bead)
    adds = [solid([bx(-wall, -wall, bh, ox, oy, t)] + lug_body(top), [bx(sk, sk, -1, ix - 2 * sk, iy - 2 * sk, top + 2)])]
    adds.append(ring(-m - bw / 2, -m - bw / 2, ix + m + bw / 2, iy + m + bw / 2, bw, 0, bh + e))          # the bead
    # inside skirt, its free edge bevelled the same way, so condensation runs off it onto the lid and out the drain
    in_profile = [(-g, -d_in), (sk, -d_in + sk + g), (sk, bh + e), (-g, bh + e)]
    adds += [skirt_bar(in_profile, L, place, w0=-g) for L, place in (
        (ix + 2 * g, lambda u, w: (w, u)), (ix + 2 * g, lambda u, w: (w, iy - u)),
        (iy + 2 * g, lambda u, w: (u, w)), (iy + 2 * g, lambda u, w: (ix - u, w)))]
    # Outside skirts, between the lugs, full height so they join the web's edge along its whole thickness. Their free
    # edge is bevelled at 45 degrees, sloping down and away from the wall when the box hangs lid-down, so water running
    # down the wall slides off it instead of sitting on a ledge against the seal.
    out_profile = [(-g, -d_out), (sk, -d_out + sk + g), (sk, top), (-g, top)]
    adds += [skirt_bar(out_profile, L, place) for L, place in (
        (ix, lambda u, w: (w, -wall - u)), (ix, lambda u, w: (w, iy + wall + u)),
        (iy, lambda u, w: (-wall - u, w)), (iy, lambda u, w: (ix + wall + u, w)))]
    cuts = [cz(lx, ly, -1, screw_d + 0.2, top + 2, 32) for lx, ly in lugs]             # the lid's screws
    ob = solid(adds, cuts)
    ob.data.transform(Matrix.Translation((0, 0, top)) @ Matrix.Rotation(math.pi, 4, 'X'))
    return ob


def screw_holes():
    return [circle(screw_d, 32, sx * plate_screw[0], sy * plate_screw[1]) for sx in (-1, 1) for sy in (-1, 1)]


def plate():
    """The port's cover plate, flat. The plug passes through the slot, and the grommet then fills it."""
    return ring(roundrect(plate_w, plate_h, plate_r), roundrect(slot_w, slot_h, 3), 0, plate_t, screw_holes())


def port_gasket():
    """A flat TPU ring between the plate and the wall: the seal round the opening."""
    return ring(roundrect(plate_w, plate_h, plate_r), roundrect(port_w + 2, port_h + 2, 3), 0, port_gasket_t, screw_holes())


def grommet():
    """A slit TPU grommet: an outside flange, a body that press-fits the plate's slot, the port gasket and the wall's
    opening, a barb that snaps past the inside of the wall so it can't pull out, a cable hole, and a slit from the
    hole to the edge so it fits round a cable that already has its plug. Print it flange down."""
    body_len = plate_t + port_gasket_t + wall
    sq, bb = grommet_squeeze, grommet_barb
    z = grommet_flange + body_len
    # the barb: flares out over 0.6 mm (printable without support), then holds 0.6 mm, then tapers back in to push
    barb = [prism(roundrect(slot_w + sq + bb, slot_h + sq + bb, 3), z, 0.6),
            prism(roundrect(slot_w + sq + 2 * bb, slot_h + sq + 2 * bb, 3), z + 0.6, 0.6),
            prism(roundrect(slot_w + sq + bb, slot_h + sq + bb, 3), z + 1.2, 0.6)]
    top = z + 1.8
    return solid([prism(roundrect(slot_w + 8, slot_h + 8, 5), 0, grommet_flange),
                  prism(roundrect(slot_w + sq, slot_h + sq, 3), grommet_flange, body_len + e)] + barb,
                 [cz(0, 0, -e, cable_d - 0.4, top + 2 * e, 32),
                  bx(-0.3, 0, -e, 0.6, (slot_h + 8) / 2 + e, top + 2 * e)])


def wall_grommet(cable, hd):
    """A snap-in TPU grommet for a round entry hole: an outside flange, a neck that fills the wall, a chamfered
    inside flange so it pushes through, and a bore that grips the cable. Print it flange down."""
    fl = 1.6
    return solid([cz(0, 0, 0, hd + 5, fl), cz(0, 0, fl, hd + 0.3, wall), cone(hd + 0.3, hd + 2.6, fl + wall, fl)],
                 [cz(0, 0, -e, cable - 0.4, 2 * fl + wall + 2 * e, 32)])


def coupon():
    """The fit coupon: the pack's tray (its rim cut to 6 mm) and one pocket per board, in their real places, on a
    thin plate with no walls, lugs, ears or holes. Print it to check the boards before the box."""
    c, t, m = 1.6, 1.6, 1
    adds = [bx(px - rt, py - rt, 0, pw + 2 * rt, pd + 2 * rt, c), tray(c, 6)]
    for x, y, w, d in ((chx, cy0, charger[0], charger[1]), (drx, dry, driver[0], driver[1]), (lx0, ly0, logic[1], logic[0])):
        adds.append(bx(x - clear - t - m, y - clear - t - m, 0, w + 2 * clear + 2 * t + 2 * m, d + 2 * clear + 2 * t + 2 * m, c))
    board_adds, board_cuts = boards(c)
    return solid(adds + board_adds, board_cuts)


PARTS = {"base": base, "lid": lid, "gasket": gasket, "coupon": coupon, "plate": plate,
         "port_gasket": port_gasket, "grommet": grommet,
         "strip_grommet": lambda: wall_grommet(strip_cable_d, gland_d[0]),
         "door_grommet": lambda: wall_grommet(door_cable_d, gland_d[1])}
FILES = {"coupon": "fit_coupon", "gasket": "gasket_TPU", "port_gasket": "port_gasket_TPU", "grommet": "grommet_TPU",
         "strip_grommet": "strip_grommet_TPU", "door_grommet": "door_grommet_TPU"}

if __name__ == "__main__":
    wanted = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else list(PARTS)
    out = os.environ.get("ENCLOSURE_OUT", OUT)
    for name in wanted:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        ob = PARTS[name]()
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        path = os.path.join(out, FILES.get(name, name) + ".stl")
        bpy.ops.wm.stl_export(filepath=path, export_selected_objects=True)
        print("wrote", path)
