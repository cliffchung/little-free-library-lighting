"""Little Free Library electronics box: parametric model (build123d).

Run:  python enclosure.py [outdir]    -> base.stl, lid.stl, gasket.stl, fit_coupon.stl, preview.png-ready STEPs

Coordinates: X across, Y from the gland wall (Y=0, the wall that faces DOWN when mounted) to the
top wall, Z up from the floor (the back, against the post). All sizes in mm.
Every board size marked (nominal) is from the datasheet/shop page; verify with calipers and edit the
numbers below, then re-run. Print `fit_coupon.stl` first (about 20 min) to check them.
"""
import sys
from pathlib import Path
from build123d import (Box, Cylinder, Pos, Rot, Axis, Align, Location, export_stl, export_step,
                       Compound, Plane, extrude, Rectangle, offset, Kind, fillet)

# ---- parts (nominal sizes, mm) ----
PACK = (66.6, 55.3, 18.7)        # Adafruit #5035, 3x18650 pack
CHARGER = (45.0, 26.0)           # Adafruit #4755 bq24074 (nominal ~1.7 x 1.0 in)
DRIVER = (25.4, 17.7)            # Adafruit #5648 MOSFET driver; drives both strips
LOGIC = (72.0, 34.0)             # perfboard carrying the Wio-SX1262 + XIAO; sized to the 7x3 cm board
CLEAR = 1.2                      # clearance added per side to every pocket

# ---- box ----
WALL = 3.2
INNER_X, INNER_Y, INNER_Z = 136.0, 108.0, 42.0
FLOOR = 3.0
LID = 3.0
GLAND_D = 12.6                   # PG7 thread
GLAND_Z = 22.0
GLAND_X = [19, 45, 71, 97, 123]  # panel, outside strip, inside strip, door contact, spare
GLAND_KEEPOUT_Y = 12.0           # inner space left clear for the gland locknuts
RT = 1.6                         # the battery tray's rim, OUTSIDE the pack's footprint
WIRE_LEN = 24.0                  # the rim is open this far back from the wire corner (+X, +Y)
LUG = 13.0
SCREW_D, INSERT_D, INSERT_DEPTH = 3.4, 4.2, 5.5   # M3 and a #4255 heat-set insert
GROOVE_W, GROOVE_D = 2.3, 1.6    # gasket groove in the lid
EAR = 14.0

OX, OY = INNER_X + 2 * WALL, INNER_Y + 2 * WALL
H = FLOOR + INNER_Z


def box(x0, y0, z0, sx, sy, sz):
    return Pos(x0 + sx / 2, y0 + sy / 2, z0 + sz / 2) * Box(sx, sy, sz)


def cyl_z(x, y, z0, d, h):
    return Pos(x, y, z0 + h / 2) * Cylinder(d / 2, h)


def cyl_y(x, z, y0, d, h):
    return Pos(x, y0 + h / 2, z) * Rot(X=90) * Cylinder(d / 2, h)


def pocket(x0, y0, w, d, tall=5.0, strap=True):
    """Four corner brackets (ledge + wall) holding a board, plus zip-tie slots through the floor."""
    w += 2 * CLEAR
    d += 2 * CLEAR
    x0 -= CLEAR
    y0 -= CLEAR
    parts = []
    t, arm = 1.6, 9.0
    for cx, sx in ((x0, 1), (x0 + w, -1)):
        for cy, sy in ((y0, 1), (y0 + d, -1)):
            ax = box(cx if sx > 0 else cx - arm, cy if sy > 0 else cy - t, FLOOR, arm, t, tall)
            ay = box(cx if sx > 0 else cx - t, cy if sy > 0 else cy - arm, FLOOR, t, arm, tall)
            parts += [ax, ay]
    cuts = []
    if strap:
        for fx in (0.3, 0.7):
            cuts.append(box(x0 + w * fx - 2.0, y0 - 5.0, 0, 4.0, 1.8, FLOOR + 0.1))
            cuts.append(box(x0 + w * fx - 2.0, y0 + d + 3.2, 0, 4.0, 1.8, FLOOR + 0.1))
    return parts, cuts


def build_base(height=H, with_features=True):
    shell = box(-WALL, -WALL, 0, OX, OY, height)
    cavity = box(0, 0, FLOOR, INNER_X, INNER_Y, height)
    base = shell - cavity

    # corner lugs (outside the gasket) for the lid screws; the insert goes in the base lug
    lug_pos = [(-WALL - LUG / 2 + 3, -WALL - LUG / 2 + 3), (INNER_X + WALL + LUG / 2 - 3, -WALL - LUG / 2 + 3),
               (-WALL - LUG / 2 + 3, INNER_Y + WALL + LUG / 2 - 3), (INNER_X + WALL + LUG / 2 - 3, INNER_Y + WALL + LUG / 2 - 3)]
    lug_h = height
    for (lx, ly) in lug_pos:
        lug = cyl_z(lx, ly, 0, LUG, lug_h)
        # fill back to the wall so the lug is one piece with the shell
        cx = 0 if lx < 0 else INNER_X
        cy = 0 if ly < 0 else INNER_Y
        fill = box(min(lx, cx), min(ly, cy), 0, abs(lx - cx), abs(ly - cy), lug_h)
        base = base + lug + fill
        base = base - cyl_z(lx, ly, height - INSERT_DEPTH, INSERT_D, INSERT_DEPTH + 0.1)

    # mounting ears on the back plate, one each side at mid height of the Y span
    for sx in (-1, 1):
        ex = (-WALL - EAR / 2 + 2) if sx < 0 else (INNER_X + WALL + EAR / 2 - 2)
        ear = box(ex - EAR / 2, OY / 2 - WALL - 11, 0, EAR, 22, 4.0)
        base = base + ear
        base = base - cyl_z(ex, OY / 2 - WALL, -0.1, 4.6, 4.4)
        base = base - cyl_z(ex, OY / 2 - WALL, 1.6, 9.0, 3.0)  # screw head counterbore on the front side

    if not with_features:
        return base

    # glands on the Y=0 wall
    for gx in GLAND_X:
        base = base - cyl_y(gx, GLAND_Z, -WALL - 0.1, GLAND_D, WALL + 0.3)
    # weep hole at the bottom edge of the gland wall (low point when the box is mounted)
    base = base - cyl_y(INNER_X - 8, FLOOR + 2.0, -WALL - 0.1, 2.0, WALL + 0.3)

    # layout (y starts past the gland locknut keepout)
    y = GLAND_KEEPOUT_Y
    pw, pd = PACK[0] + 2 * CLEAR, PACK[1] + 2 * CLEAR
    adds, cuts = [], []
    # battery pack bay: low walls, plus strap slots so a zip-tie holds it down
    px, py = 3.0, y
    # the rim sits OUTSIDE the pack (pw x pd already has the clearance); it is open at the +X end from
    # y = py + 10 to the wire corner, and along +Y near that corner, for the pack's wires and plug
    rim = box(px - RT, py - RT, FLOOR, pw + 2 * RT, pd + 2 * RT, 12) - box(px, py, FLOOR - 0.1, pw, pd, 13)
    rim = rim - box(px + pw - 0.05, py + 10, FLOOR - 0.1, RT + 0.1, pd + RT - 10 + 0.05, 13)
    rim = rim - box(px + pw - WIRE_LEN, py + pd - 0.05, FLOOR - 0.1, WIRE_LEN + RT + 0.05, RT + 0.1, 13)
    adds.append(rim)
    for fx in (0.3, 0.7):
        cuts.append(box(px + pw * fx - 2.0, py - RT - 4.0, 0, 4.0, 1.8, FLOOR + 0.1))
        cuts.append(box(px + pw * fx - 2.0, py + pd + RT + 2.2, 0, 4.0, 1.8, FLOOR + 0.1))
    # charger and driver below the pack (toward the far wall)
    cy = py + pd + RT + 6.0
    a, c = pocket(px, cy, CHARGER[0], CHARGER[1])
    adds += a
    cuts += c
    dx = px + CHARGER[0] + 2 * CLEAR + 8.0
    a, c = pocket(dx, cy, DRIVER[0], DRIVER[1])
    adds += a
    cuts += c
    # logic board on the right, long side along Y
    lx0 = max(px + pw + RT, dx + DRIVER[0] + 2 * CLEAR) + 6.0
    a, c = pocket(lx0, y + 4.0, LOGIC[1], LOGIC[0], tall=6.0)
    adds += a
    cuts += c
    for p in adds:
        base = base + p
    for c in cuts:
        base = base - c
    return base


def build_lid():
    lid = box(-WALL, -WALL, 0, OX, OY, LID)
    lug_pos = [(-WALL - LUG / 2 + 3, -WALL - LUG / 2 + 3), (INNER_X + WALL + LUG / 2 - 3, -WALL - LUG / 2 + 3),
               (-WALL - LUG / 2 + 3, INNER_Y + WALL + LUG / 2 - 3), (INNER_X + WALL + LUG / 2 - 3, INNER_Y + WALL + LUG / 2 - 3)]
    for (lx, ly) in lug_pos:
        cx = 0 if lx < 0 else INNER_X
        cy = 0 if ly < 0 else INNER_Y
        lid = lid + cyl_z(lx, ly, 0, LUG, LID) + box(min(lx, cx), min(ly, cy), 0, abs(lx - cx), abs(ly - cy), LID)
        lid = lid - cyl_z(lx, ly, -0.1, SCREW_D, LID + 0.2)
        lid = lid - cyl_z(lx, ly, LID - 1.8, 6.4, 2.0)
    # gasket groove in the underside, centred on the wall
    mid = WALL / 2
    outer = box(-mid - GROOVE_W / 2, -mid - GROOVE_W / 2, 0, INNER_X + 2 * mid + GROOVE_W, INNER_Y + 2 * mid + GROOVE_W, GROOVE_D)
    inner = box(-mid + GROOVE_W / 2, -mid + GROOVE_W / 2, -0.1, INNER_X + 2 * mid - GROOVE_W, INNER_Y + 2 * mid - GROOVE_W, GROOVE_D + 0.2)
    lid = lid - (outer - inner)
    # print upside down: the flat outer face is the bed face, so flip so groove faces up
    return lid


def build_gasket():
    mid = WALL / 2
    t = 0.2  # the gasket is a little narrower than the groove
    gw = GROOVE_W - 0.3
    outer = box(-mid - gw / 2, -mid - gw / 2, 0, INNER_X + 2 * mid + gw, INNER_Y + 2 * mid + gw, GROOVE_D + 0.6)
    inner = box(-mid + gw / 2, -mid + gw / 2, -0.1, INNER_X + 2 * mid - gw, INNER_Y + 2 * mid - gw, GROOVE_D + 0.8)
    return outer - inner


if __name__ == "__main__":
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    out.mkdir(parents=True, exist_ok=True)
    base, lid, gasket = build_base(), build_lid(), build_gasket()
    coupon = build_base(height=FLOOR + 14)
    lid_flipped = Pos(0, 0, LID) * Rot(X=180) * lid
    for name, part in (("base", base), ("lid", lid_flipped), ("gasket_TPU", gasket), ("fit_coupon", coupon)):
        export_stl(part, str(out / f"{name}.stl"))
        bb = part.bounding_box()
        print(f"{name}: {bb.size.X:.1f} x {bb.size.Y:.1f} x {bb.size.Z:.1f} mm, volume {part.volume/1000:.1f} cm3")
    export_step(base, str(out / "base.step"))
    export_step(lid, str(out / "lid.step"))
