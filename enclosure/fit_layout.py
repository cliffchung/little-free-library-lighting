"""Draws how the parts sit in the electronics box, to scale: a top view and a side view.

    python3 fit_layout.py [out.png]

The numbers come from enclosure.scad (the layout formulas below mirror its base() module), so
change a board size there, re-run this, and the picture follows. Sizes marked ~ are estimates.
Needs matplotlib only.
"""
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
gland_d, gland_z, keepout = P["gland_d"], P["gland_z"], P["gland_keepout"]

# the layout, as base() computes it
px, py = 3.0, keepout
pw, pd = pack[0] + 2 * clear, pack[1] + 2 * clear      # the tray's inside, with the clearance
cy0 = py + pd + rt + 6
dx = px + charger[0] + 2 * clear + 8
lx0 = max(px + pw + rt, dx + driver[0] + 2 * clear) + 6
ly0 = py + 4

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
label(ix - 2, keepout + 2.4, "strip below kept clear for the gland nuts", 7.5, ha="right", color="#6b5f3c")
names = ["panel", "outside\nstrip", "inside\nstrip", "door\ncontact", "spare"]
for gx, nm in zip(gland_x, names):
    ax.add_patch(Circle((gx, 0), gland_d / 2, fc="#f6f3ea", ec=INK, lw=1.2, zorder=3))
    label(gx, gland_d / 2 + 3.0, nm, 7.5, z=7)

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
label(cx + wire_relief + 1.5, cy_ - 8, "JST plug\nand wires", 7.5, ha="left")
ax.add_patch(Rectangle((px + pw - wire_len, py + pd - 0.2), wire_len + rt, rt + 0.4, fc="#f6f3ea", ec="none", zorder=2.4))
label(cx + wire_relief / 2 + 2, cy_ + 5.5, "room for the pack wires\n(corner assumed: +X, +Y)", 8, "bold", "#c62f2f")

# charger and driver
rect(px, cy0, charger[0], charger[1], "#9fd1a8", lw=1.6, z=3)
label(px + charger[0] / 2, cy0 + charger[1] / 2 + 2.5, "Solar charger", 10, "bold")
label(px + charger[0] / 2, cy0 + charger[1] / 2 - 3, f"~{charger[0]:g} x {charger[1]:g} mm (estimate)", 8)
rect(dx, cy0, driver[0], driver[1], "#9db8e8", lw=1.6, z=3)
label(dx + driver[0] / 2, cy0 + driver[1] / 2 + 2.5, "MOSFET driver", 9, "bold")
label(dx + driver[0] / 2, cy0 + driver[1] / 2 - 3, f"{driver[0]:g} x {driver[1]:g} mm", 8)

# the logic board: perfboard on the right, long side along Y
rect(lx0, ly0, logic[1], logic[0], "#d8c8ef", lw=1.6, z=3)
label(lx0 + logic[1] / 2, ly0 + logic[0] - 5, "Perfboard", 10, "bold")
label(lx0 + logic[1] / 2, ly0 + logic[0] - 10.5, f"~{logic[1]:g} x {logic[0]:g} mm (estimate)", 8)
rect(lx0 + 5, ly0 + 22, 21, 30, "#b79ce0", lw=1.2, z=4)
label(lx0 + 15.5, ly0 + 37, "XIAO +\nradio\nstack", 8.5, "bold")
label(lx0 + 15.5, ly0 + 27, "~23 mm tall", 7.5)
ax.plot([lx0 + logic[1] + 1.2] * 2, [ly0 + 12, ly0 + logic[0] - 20], color=INK, lw=3, zorder=5, solid_capstyle="round")
label(lx0 + logic[1] + 2.4, ly0 + 6, "antenna,\nupright", 7.5, ha="left")

# the fuse holder and slack, in the free corner
fx0, fy0, fw, fh = lx0, ly0 + logic[0] + 4, ix - lx0 - 3, iy - (ly0 + logic[0] + 4) - 3
rect(fx0, fy0, fw, fh, "none", ls="--", lw=1.2, z=3)
label(fx0 + fw / 2, fy0 + fh / 2, "inline fuse holder (~30 x 10 mm)\nsilica gel, wire slack", 8)
# free strip beside the pack, between it and the other parts
label(px + pw + rt + 9, py + 19, "free", 8, color="#8a8672")

# overall size
ax.annotate("", xy=(0, -wall - 5), xytext=(ix, -wall - 5), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
label(ix / 2, -wall - 7.5, f"inside {ix:g} mm", 9)
ax.annotate("", xy=(ix + wall + 4, 0), xytext=(ix + wall + 4, iy), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
ax.text(ix + wall + 6.5, iy / 2, f"inside {iy:g} mm", rotation=90, fontsize=9, va="center", ha="center")
ax.set_xlim(-8, ix + wall + 12)
ax.set_ylim(-wall - 12, iy + wall + 4)
ax.axis("off")
fig.text(0.04, 0.955, "How the parts sit in the electronics box (top view, to scale)", fontsize=15, fontweight="bold", color=INK)
fig.text(0.04, 0.932, "Lid off. Mounted, the gland wall is at the bottom. Boards marked ~ are estimates: check them with the fit coupon.",
         fontsize=9.5, color="#566272")

# side view: looking along +Y from the gland wall, heights to scale
sx = fig.add_axes([0.04, 0.05, 0.92, 0.22])
sx.set_aspect("equal")
top = floor_t + iz
tail, stack = 2.5, 1.6 + 23.0
sx.add_patch(Rectangle((-wall, 0), ix + 2 * wall, floor_t, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((-wall, 0), wall, top, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((ix, 0), wall, top, fc="#555e6a", ec=INK, lw=1.2))
sx.add_patch(Rectangle((-wall, top), ix + 2 * wall, 3, fc="#8a93a0", ec=INK, lw=1.2))
sx.text(ix / 2, top + 1.5, "lid", fontsize=8, ha="center", va="center", color="white")
sx.add_patch(Rectangle((bx0, floor_t), pack[0], pack[2], fc="#f0b861", ec=INK, lw=1.4, zorder=2))
sx.text(bx0 + pack[0] / 2, floor_t + pack[2] / 2, f"battery pack, {pack[2]:g} mm tall", fontsize=8.5, ha="center", va="center", zorder=5)
# the charger and driver are behind the pack from here: dashed
sx.add_patch(Rectangle((px, floor_t), charger[0], 8, fc="none", ec=INK, lw=1.0, ls="--", zorder=4))
sx.text(px + charger[0] / 2, floor_t + 2.2, "charger (behind)", fontsize=7, ha="center", va="center", zorder=5)
sx.add_patch(Rectangle((dx, floor_t), driver[0], 7, fc="none", ec=INK, lw=1.0, ls="--", zorder=4))
sx.text(dx + driver[0] / 2, floor_t + 2.2, "driver (behind)", fontsize=7, ha="center", va="center", zorder=5)
sx.add_patch(Rectangle((lx0, floor_t + tail), logic[1], stack, fc="#d8c8ef", ec=INK, lw=1.4))
sx.text(lx0 + logic[1] / 2, floor_t + tail + stack / 2, "perfboard +\nXIAO + radio\n~25 mm", fontsize=8, ha="center", va="center")
for gx in gland_x:
    sx.add_patch(Circle((gx, gland_z), gland_d / 2, fc="none", ec="#8a93a0", lw=1.0, ls=":", zorder=1))
sx.text(gland_x[0] - 8, top - 3, "glands (dotted) are in the near wall", fontsize=7.5, ha="left", color="#566272")
free = top - (floor_t + tail + stack)
ax_x = lx0 + logic[1] / 2
sx.annotate("", xy=(ax_x, floor_t + tail + stack), xytext=(ax_x, top),
            arrowprops=dict(arrowstyle="<->", color="#c62f2f", lw=1.2))
sx.text(ax_x - 3, (top + floor_t + tail + stack) / 2, f"~{free:.0f} mm spare above the stack", fontsize=8, color="#c62f2f", va="center", ha="right")
sx.annotate("", xy=(-wall - 4, 0), xytext=(-wall - 4, top + 3), arrowprops=dict(arrowstyle="<->", color=INK, lw=1))
sx.text(-wall - 6, (top + 3) / 2, f"{top + 3:g} mm outside", rotation=90, fontsize=8.5, ha="right", va="center")
sx.set_xlim(-wall - 14, ix + wall + 12)
sx.set_ylim(-3, top + 6)
sx.axis("off")
fig.text(0.04, 0.285, "Side view, from the gland wall, to scale", fontsize=11, fontweight="bold", color=INK)

out = Path(sys.argv[1]) if len(sys.argv) > 1 else here / "fit_layout.png"
fig.savefig(out, facecolor="white")
print("wrote", out)
