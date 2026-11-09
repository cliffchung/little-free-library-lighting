"""Draws how the parts sit in the electronics box, to scale: a top view and a side view.

    python3 fit_layout.py [out.png]

The numbers come from enclosure.scad (the layout formulas below mirror its base() module), so
change a board size there, re-run this, and the picture follows. Sizes marked ~ are estimates.
Needs matplotlib only.
"""
import json
import re
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, Circle, FancyArrowPatch

here = Path(__file__).parent
src = (here / "enclosure.scad").read_text()
src = re.sub(r"//.*", "", src)
P = {}
for m in re.finditer(r"(\w+)\s*=\s*\[([^\]]+)\]\s*;", src):
    P[m.group(1)] = [float(v) for v in m.group(2).split(",")]
for m in re.finditer(r"(?<![\w\[])(\w+)\s*=\s*(-?\d+(?:\.\d+)?)\s*;", src):
    P.setdefault(m.group(1), float(m.group(2)))

pack, charger, driver, logic = P["pack"], P["charger"], P["driver"], P["logic"]
clear, wall, floor_t = P["clear"], P["wall"], P["floor_t"]
ix, iy, iz = P["ix"], P["iy"], P["iz"]
rt, wire_len, wire_relief = P["rt"], P["wire_len"], P["wire_relief"]
gland_x = [float(v) for v in re.search(r"gland_x\s*=\s*\[([^\]]+)\]", src).group(1).split(",")]
gland_d, gland_z, keepout = P["gland_d"], P["gland_z"], P["gland_keepout"]     # gland_d is a list: one hole per entry

# the layout, as base() computes it
px, py = 3.0, keepout
pw, pd = pack[0] + 2 * clear, pack[1] + 2 * clear      # the tray's inside, with the clearance
cy0 = py + pd + rt + 5
chx = P["usb_room"]
holes = {k: json.loads(re.search(k + r"\s*=\s*(\[\[.*?\]\])\s*;", src).group(1))
         for k in ("charger_holes", "driver_holes", "driver_pad_corners", "logic_holes", "logic_pad_corners")}
lx0 = P["lx0"]
ly0 = py + 4
drx = lx0 + (logic[1] - driver[0]) / 2            # the driver sits above the perfboard
dry = ly0 + logic[0] + 2 * (clear + 1.6) + 2

INK = "#1b2430"
fig = plt.figure(figsize=(13, 11.5), dpi=110)
fig.patch.set_facecolor("white")
ax = fig.add_axes([0.04, 0.34, 0.92, 0.60])
ax.set_aspect("equal")


def rect(x, y, w, h, fc, ec=INK, lw=1.2, ls="-", alpha=1.0, z=2, hatch=None):
    ax.add_patch(Rectangle((x, y), w, h, fc=fc, ec=ec, lw=lw, ls=ls, alpha=alpha, zorder=z, hatch=hatch))


def label(x, y, text, size=9, weight="normal", color=INK, ha="center", va="center", z=6):
    ax.text(x, y, text, fontsize=size, fontweight=weight, color=color, ha=ha, va=va, zorder=z)


# the box: inside, and the walls around it
rect(-wall, -wall, ix + 2 * wall, iy + 2 * wall, "#555e6a", ec=INK, z=0)
rect(0, 0, ix, iy, "#f6f3ea", ec=INK, z=1)
label(ix / 2, iy + wall / 2 + 0.2, "far wall", 8, color="white")

# gland nut keep-out strip and the glands
rect(0, 0, ix, keepout, "#e5ddc7", ec="none", z=1.5)
names = ["LED strips\n(one cable)", "door\ncontact"]
for gx, gd, nm in zip(gland_x, gland_d, names):
    rect(gx - gd / 2, -wall - 0.1, gd, wall + 0.2, "#f6f3ea", ec="none", z=2.5)      # the hole through the wall
    rect(gx - (gd + 2.6) / 2, 0, gd + 2.6, 1.6, "#cfe3d3", ec=INK, lw=0.8, z=2.6)    # the grommet's inside flange
    label(gx, gd / 2 + 4.0, nm, 7.5, z=7)

# the panel cable port: an oval opening in the gland wall, closed on the outside by a plate and gasket
port_x, port_w, port_h, port_z = P["port_x"], P["port_w"], P["port_h"], floor_t + iz / 2
plate_w, plate_t, port_gt = P["plate_w"], P["plate_t"], P["port_gasket_t"]
ps = P["plate_screw"]
rect(port_x - port_w / 2, -wall - 0.1, port_w, wall + 0.2, "#f6f3ea", ec="none", z=2.5)
rect(port_x - plate_w / 2, -wall - plate_t - port_gt, plate_w, plate_t + port_gt, "#cfe3d3", ec=INK, lw=1.2, ls="--", z=2.6)
for sgn in (-1, 1):
    rect(port_x + sgn * ps[0] - P["boss_d"] / 2, 0, P["boss_d"], P["boss_len"], "#c9c3b2", lw=0.8, z=2.7)
label(port_x, 11.0, "panel cable port\n(18 x 12, plate + gasket)", 7.5, z=7)

# battery tray, its rim open at the wire corner
rim_c = "#c9c3b2"
rect(px - rt, py - rt, pw + 2 * rt, rt, rim_c, lw=0.6)                                  # front
rect(px - rt, py - rt, rt, pd + 2 * rt, rim_c, lw=0.6)                                  # left
rect(px - rt, py + pd, px + pw - wire_len - (px - rt), rt, rim_c, lw=0.6)              # back, to the opening
rect(px + pw, py - rt, rt, 10 + rt, rim_c, lw=0.6)                                      # right, up to the opening
# the pack, with its wires at the +X, +Y corner
bx0, by0 = px + clear, py + clear
rect(bx0, by0, pack[0], pack[1], "#f0b861", lw=1.6, z=3)
label(bx0 + pack[0] / 2, by0 + pack[1] / 2 + 3, "Battery pack", 11, "bold")
label(bx0 + pack[0] / 2, by0 + pack[1] / 2 - 3.5, f"{pack[0]:g} x {pack[1]:g} x {pack[2]:g} mm", 9)
label(bx0 + pack[0] / 2, by0 + pack[1] / 2 - 9, "3 x 18650, Adafruit #5035", 8)
cx, cy_ = bx0 + pack[0], by0 + pack[1]
ax.add_patch(Rectangle((cx - 0.5, cy_ - 14), 0.5 + wire_relief - 2, 11, fc="#fbe3e0", ec="#c62f2f", lw=1.2, ls="--", zorder=2.5))
for dy, col in ((-5.5, "#c62f2f"), (-8.5, "#1b2430")):
    ax.plot([cx, cx + 6, cx + wire_relief - 4], [cy_ + dy, cy_ + dy, cy_ + dy + 2], color=col, lw=2.4, zorder=5, solid_capstyle="round")
rect(cx + wire_relief - 5, cy_ - 11.5, 5, 7, "#fff", lw=1.2, z=5)
label(cx + wire_relief + 1.5, cy_ - 8, "pack wires\nand plug", 7.5, ha="left", color="#c62f2f")
ax.add_patch(Rectangle((px + pw - wire_len, py + pd - 0.2), wire_len + rt, rt + 0.4, fc="#f6f3ea", ec="none", zorder=2.4))

# charger and driver
rect(chx, cy0, charger[0], charger[1], "#9fd1a8", lw=1.6, z=3)
label(chx + charger[0] / 2, cy0 + charger[1] / 2 + 8, "Solar charger", 10, "bold")
label(chx + charger[0] / 2, cy0 + charger[1] / 2 + 3, f"{charger[0]:g} x {charger[1]:g} mm (measured)", 8)
label(chx + 3.5, cy0 + charger[1] / 2 - 4, "USB-C\nDC jack", 7, ha="left")
label(chx + charger[0] - 3, cy0 + charger[1] / 2 - 5, "JST", 7, ha="right")
label(chx + charger[0] / 2, cy0 + 6, "pin header", 7)
# room for the plugs on each side of the charger
rect(1, cy0, chx - clear - 1.6 - 2, charger[1], "none", ec="#2a7f4f", ls="--", lw=1.0, z=2.4)
label((chx - clear - 1.6 + 1) / 2, cy0 + charger[1] / 2, "USB-C plug,\nor a barrel\nplug in the\nDC jack", 7.5, color="#2a7f4f")
rect(chx + charger[0] + clear + 1.6 + 0.5, cy0, P["jst_room"] - 2 * (clear + 1.6) - 1, charger[1], "none", ec="#2a7f4f", ls="--", lw=1.0, z=2.4)
label(chx + charger[0] + P["jst_room"] / 2 + clear, cy0 + charger[1] / 2, "battery JST\nplug, and the\nstrip wires", 7.5, color="#2a7f4f")
# screw posts under the mounting holes (seen from above)
def post_marks(bx_, by_, hs, post_d, pilot_dia):
    for hx, hy in hs:
        ax.add_patch(Circle((bx_ + hx, by_ + hy), post_d / 2, fc="#ffffff", ec=INK, lw=0.9, zorder=5))
        ax.add_patch(Circle((bx_ + hx, by_ + hy), pilot_dia / 2, fc=INK, ec="none", zorder=6))


def pad_marks(bx_, by_, w, d, corners):
    for cn in corners:
        rect(bx_ - clear + cn[0] * (w + 2 * clear - P["pad"]), by_ - clear + cn[1] * (d + 2 * clear - P["pad"]), P["pad"], P["pad"], "#ffffff", lw=0.9, z=5)


post_marks(chx, cy0, holes["charger_holes"], P["hole_post_d"], P["pilot_d"])
rect(drx, dry, driver[0], driver[1], "#9db8e8", lw=1.6, z=3)
post_marks(drx, dry, holes["driver_holes"], P["hole_post_d"], P["pilot_d"])
pad_marks(drx, dry, driver[0], driver[1], holes["driver_pad_corners"])
label(drx + driver[0] / 2 + 2, dry + driver[1] / 2 + 3.5, "MOSFET driver", 9, "bold")
label(drx + driver[0] / 2 + 2, dry + driver[1] / 2 - 1.5, f"{driver[0]:g} x {driver[1]:g} mm (measured)", 7)
label(drx - 2.5, dry + driver[1] / 2 + 5, "strip wire\nterminal", 6.5, ha="right", color="#2a7f4f")
label(drx + driver[0] - 5, dry + 3.2, "3-pin input", 6.5, ha="right")
# the strip cable's way in: from its entry up the corridor to the driver's terminal; the door wires to the perfboard
ax.plot([gland_x[0], gland_x[0], 90, drx - 2.5], [keepout - 4, 74, 92, dry + driver[1] / 2 + 3], color="#2a7f4f", lw=1.6, ls=":", zorder=7)
label(gland_x[0] - 1.5, 36, "strip\ncable", 7, ha="right", color="#2a7f4f")
ax.plot([gland_x[1], gland_x[1]], [keepout - 4, ly0 - 1.5], color="#2a7f4f", lw=1.6, ls=":", zorder=7)
label(gland_x[1] - 1.5, 8.5, "door wires", 7, ha="right", color="#2a7f4f")

# the logic board: perfboard on the right, long side along Y
rect(lx0, ly0, logic[1], logic[0], "#d8c8ef", lw=1.6, z=3)
label(lx0 + logic[1] / 2, ly0 + 11, "Perfboard", 10, "bold")
label(lx0 + logic[1] / 2, ly0 + 6.5, f"{logic[1]:g} x {logic[0]:g} mm (cut)", 7.5)
label(lx0 + logic[1] / 2, ly0 + 19, "six small parts:\nR1, R2 x2, R3, C1, C2", 7.5)
post_marks(lx0, ly0, holes["logic_holes"], P["logic_post_d"], P["logic_pilot_d"])
pad_marks(lx0, ly0, logic[1], logic[0], holes["logic_pad_corners"])
sx_w, sx_d = 18, 21                                  # the XIAO, with the radio board under it
rect(lx0 + (logic[1] - sx_w) / 2, ly0 + logic[0] - sx_d - 3, sx_w, sx_d, "#b79ce0", lw=1.2, z=4)
label(lx0 + logic[1] / 2, ly0 + logic[0] - sx_d / 2 - 3 + 2, "XIAO +\nradio", 8.5, "bold")
label(lx0 + logic[1] / 2, ly0 + logic[0] - sx_d / 2 - 3 - 4, "18 x 21,\n~23 mm tall", 7)
ax.plot([lx0 + logic[1] + clear + 2.2] * 2, [ly0 + 22, ly0 + logic[0] - 3], color=INK, lw=3, zorder=5, solid_capstyle="round")
label(lx0 + logic[1] + clear + 3.6, ly0 + 14, "antenna,\nupright", 7.5, ha="left")

# the fuse holder and slack, in the free corner
# the inline fuse holder lies in the corridor between the pack and the perfboard
fx0, fw = 80.5, (lx0 - clear - 1.6 - 1.2) - 80.5
fy0 = py + 2
fh = (py + pd - 14) - 2 - fy0
rect(fx0, fy0, fw, fh, "none", ls="--", lw=1.2, z=3)
label(fx0 + fw / 2, fy0 + fh / 2, "inline\nfuse\nholder\n~30 x 10", 7.5)
# free strip beside the pack, between it and the other parts

# overall size
ax.annotate("", xy=(0, -wall - 10), xytext=(ix, -wall - 10), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
label(ix / 2, -wall - 12.5, f"inside {ix:g} mm", 9)
ax.annotate("", xy=(ix + wall + 4, 0), xytext=(ix + wall + 4, iy), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
ax.text(ix + wall + 6.5, iy / 2, f"inside {iy:g} mm", rotation=90, fontsize=9, va="center", ha="center")
ax.set_xlim(-8, ix + wall + 12)
ax.set_ylim(-wall - 16, iy + wall + 4)
ax.axis("off")
fig.text(0.04, 0.955, "How the parts sit in the electronics box (top view, to scale)", fontsize=15, fontweight="bold", color=INK)
fig.text(0.04, 0.932, "Lid off. Mounted, the gland wall is at the bottom. Charger, driver and pack are measured; the perfboard is cut to 3 x 5 cm. The pack's wire corner (+X, +Y) is an assumption.",
         fontsize=9.5, color="#566272")

# side view: looking along +Y from the gland wall, heights to scale
sx = fig.add_axes([0.04, 0.05, 0.92, 0.22])
sx.set_aspect("equal")
top = floor_t + iz
tail, stack = P["logic_tails"], 1.6 + 23.0
sx.add_patch(Rectangle((-wall, 0), ix + 2 * wall, floor_t, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((-wall, 0), wall, top, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((ix, 0), wall, top, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((-wall, top), ix + 2 * wall, 3, fc="#8a93a0", ec=INK, lw=1.2))
sx.text(ix / 2, top + 1.5, "lid", fontsize=8, ha="center", va="center", color="white")
sx.add_patch(Rectangle((bx0, floor_t), pack[0], pack[2], fc="#f0b861", ec=INK, lw=1.4, zorder=2))
sx.text(bx0 + pack[0] / 2, floor_t + 4.5, f"battery pack, {pack[2]:g} mm tall", fontsize=8.5, ha="center", va="center", zorder=5)
# the charger and driver are behind the pack from here: dashed
sx.add_patch(Rectangle((chx, floor_t + P["charger_pins"]), charger[0], 8, fc="none", ec=INK, lw=1.0, ls="--", zorder=4))
sx.text(chx + charger[0] / 2, floor_t + P["charger_pins"] + 2.2, "charger (behind), on posts", fontsize=7, ha="center", va="center", zorder=5)
sx.add_patch(Rectangle((drx, floor_t + P["driver_pins"]), driver[0], 7, fc="none", ec=INK, lw=1.0, ls="--", zorder=4))
sx.text(drx + driver[0] / 2, floor_t + P["driver_pins"] + 2.2, "driver (behind), on posts", fontsize=7, ha="center", va="center", zorder=5)
sx.add_patch(Rectangle((lx0, floor_t + tail), logic[1], stack, fc="#d8c8ef", ec=INK, lw=1.4))
sx.text(lx0 + logic[1] / 2, floor_t + tail + stack / 2, "perfboard +\nXIAO + radio\n~25 mm", fontsize=8, ha="center", va="center")
sx.add_patch(Rectangle((0, floor_t), ix, iz, fc="#8a93a0", alpha=0.10, ec="none", zorder=0))
sx.text(ix, -1.2, "the faint grey is the near wall (the gland wall); its holes are dashed", fontsize=7, color="#566272", ha="right", va="top")
for gx, gd in zip(gland_x, gland_d):
    sx.add_patch(Circle((gx, gland_z), gd / 2, fc="none", ec="#566272", lw=1.2, ls="--", zorder=10))
sx.text(gland_x[0] - 16, top - 8, "entry holes (dashed) are in the near wall", fontsize=7.5, ha="left", color="#566272")
sx.add_patch(Rectangle((port_x - port_w / 2, port_z - port_h / 2), port_w, port_h, fc="none", ec="#2a7f4f", lw=1.3, ls="--", zorder=1))
sx.text(port_x, port_z + port_h / 2 + 2, f"panel port {port_w:g} x {port_h:g}", fontsize=7.5, ha="center", color="#2a7f4f")
free = top - (floor_t + tail + stack)
ax_x = lx0 + logic[1] / 2
sx.annotate("", xy=(ax_x, floor_t + tail + stack), xytext=(ax_x, top),
            arrowprops=dict(arrowstyle="<->", color="#c62f2f", lw=1.2))
sx.text(ax_x - 3, (top + floor_t + tail + stack) / 2, f"~{free:.0f} mm spare above the stack", fontsize=8, color="#c62f2f", va="center", ha="right")
sx.annotate("", xy=(-wall - 4, 0), xytext=(-wall - 4, top + 3), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
sx.text(-wall - 6, (top + 3) / 2, f"{top + 3:g} mm outside", rotation=90, fontsize=8.5, ha="right", va="center")
sx.set_xlim(-wall - 14, ix + wall + 12)
sx.set_ylim(-6, top + 6)
sx.axis("off")
fig.text(0.04, 0.285, "Side view, from the gland wall, to scale", fontsize=11, fontweight="bold", color=INK)

out = Path(sys.argv[1]) if len(sys.argv) > 1 else here / "fit_layout.png"
fig.savefig(out, facecolor="white")
print("wrote", out)
