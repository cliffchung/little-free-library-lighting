#!/usr/bin/env python3
"""Generate the LED channel STLs (base, slide-in diffuser lid, two end caps).

Pure Python, no dependencies. Every part is a union of axis-aligned boxes
written as overlapping closed shells; Bambu Studio/OrcaSlicer union them when slicing.

usage: make_channel.py [--strip-w 8] [--length 240] [--cable-d 4.3] [--out DIR]
Axes: x = along the channel, y = across, z = up (lid side).
Default length 240 mm fits a Bambu X1C bed (256 x 256) with room for the skirt.
"""
import argparse, os, struct


def tris_for(b):
    x0, x1, y0, y1, z0, z1 = b
    v = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    quads = ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3))
    c = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    out = []
    for q in quads:
        for i, j, k in ((q[0], q[1], q[2]), (q[0], q[2], q[3])):
            a, b2, d = v[i], v[j], v[k]
            n = ((b2[1] - a[1]) * (d[2] - a[2]) - (b2[2] - a[2]) * (d[1] - a[1]),
                 (b2[2] - a[2]) * (d[0] - a[0]) - (b2[0] - a[0]) * (d[2] - a[2]),
                 (b2[0] - a[0]) * (d[1] - a[1]) - (b2[1] - a[1]) * (d[0] - a[0]))
            out.append((a, b2, d) if sum(n[m] * (a[m] - c[m]) for m in range(3)) > 0 else (a, d, b2))
    return out


def write_stl(path, boxes):
    tris = [t for b in boxes for t in tris_for(b)]
    with open(path, "wb") as f:
        f.write(b"led channel".ljust(80, b"\0"))
        f.write(struct.pack("<I", len(tris)))
        for t in tris:
            f.write(struct.pack("<12fH", 0, 0, 0, *[c for p in t for c in p], 0))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--strip-w", type=float, default=8.0, help="measured strip width, mm")
    ap.add_argument("--length", type=float, default=240.0)
    ap.add_argument("--depth", type=float, default=9.0, help="floor to underside of lid")
    ap.add_argument("--lid-t", type=float, default=1.0, help="diffuser thickness")
    ap.add_argument("--cable-d", type=float, default=4.3, help="cable diameter for the cap hole")
    ap.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "stl"))
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    clr, wall, groove_in, floor_t, gclr = 0.3, 2.0, 0.8, 1.2, 0.2
    iw = a.strip_w + 2 * clr
    ow = iw + 2 * wall
    L = a.length
    gz0 = floor_t + a.depth
    gz1 = gz0 + a.lid_t + gclr
    top = gz1 + 1.2

    # base: floor with a 2.5 mm weep hole near x=6, two walls each with a lid groove
    h = 2.5
    hx0, hx1 = 6.0, 6.0 + h
    hy0 = ow / 2 - h / 2
    hy1 = hy0 + h
    base = [(0, hx0, 0, ow, 0, floor_t), (hx1, L, 0, ow, 0, floor_t),
            (hx0, hx1, 0, hy0, 0, floor_t), (hx0, hx1, hy1, ow, 0, floor_t)]
    for y0, y1 in ((0, wall), (ow - wall, ow)):
        base += [(0, L, y0, y1, 0, gz0), (0, L, y0, y1, gz1, top)]
    skin = wall - groove_in
    base += [(0, L, 0, skin, gz0, gz1), (0, L, ow - skin, ow, gz0, gz1)]
    write_stl(os.path.join(a.out, "base.stl"), base)

    # lid: rides in the grooves, slides in from either end
    lw = iw + 2 * groove_in - 0.4
    ly0 = (ow - lw) / 2
    write_stl(os.path.join(a.out, "lid.stl"), [(0, L - 0.5, ly0, ly0 + lw, 0, a.lid_t)])

    # end caps: plate over the whole end + plug into the cavity (plate faces -x)
    plate_t, plug_l = 2.0, 5.0
    pw, pd = iw - 0.3, a.depth - 0.3
    py0 = (ow - pw) / 2

    def cap(hole):
        if not hole:
            return [(-plate_t, 0, 0, ow, 0, top), (0, plug_l, py0, py0 + pw, floor_t, floor_t + pd)]
        r, cy, cz = hole / 2, ow / 2, floor_t + a.depth / 2
        b = [(-plate_t, 0, 0, ow, 0, cz - r), (-plate_t, 0, 0, ow, cz + r, top),
             (-plate_t, 0, 0, cy - r, cz - r, cz + r), (-plate_t, 0, cy + r, ow, cz - r, cz + r)]
        b += [(0, plug_l, py0, py0 + pw, floor_t, cz - r), (0, plug_l, py0, py0 + pw, cz + r, floor_t + pd),
              (0, plug_l, py0, cy - r, cz - r, cz + r), (0, plug_l, cy + r, py0 + pw, cz - r, cz + r)]
        return b

    write_stl(os.path.join(a.out, "cap_solid.stl"), cap(0))
    write_stl(os.path.join(a.out, "cap_cable.stl"), cap(a.cable_d))
    print(f"strip {a.strip_w} mm -> cavity {iw:.1f}, outer {ow:.1f} x {top:.1f} mm, length {L} mm; wrote {a.out}")


main()
