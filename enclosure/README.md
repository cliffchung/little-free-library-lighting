# Electronics box

A 3D-printed, gasketed box for everything at the library: the battery pack, the bq24074
charger, the MOSFET driver (it runs the outside and inside strips together), and the perfboard carrying the XIAO
and its Wio-SX1262 radio. Outside: 166 x 134 x 45 mm including the screw lugs and mounting ears.
Inside: 136 x 108 x 42 mm.

The model is `enclosure.scad` (OpenSCAD; set `part` to base, lid, gasket or coupon). `enclosure.py`
is the same model in build123d. The STLs come from the .scad.

| File | Print | Notes |
|------|-------|-------|
| `stl/fit_coupon.stl` | PETG, 20 min | The floor of the base only. Drop the real boards into it first. |
| `stl/base.stl` | PETG or ASA, 0.2 mm, 4 walls, 25% gyroid | Floor down. About 145 g. |
| `stl/lid.stl` | PETG or ASA, same | Already flipped: print as is, gasket groove facing up. |
| `stl/gasket_TPU.stl` | TPU 95A, 100% infill | Presses into the lid's groove. 2 mm silicone cord also works. |

Hardware: 4x M3 heat-set inserts (Adafruit #4255) in the base lugs, 4x M3 x 12 screws, 4x PG-7
glands, 2x No. 6 screws for the ears, zip ties through the floor slots.

- **Layout** (`fit_layout.png`, below): the battery pack sits at the left in a low tray whose rim is
  outside the pack, with 1.2 mm clearance each side. The charger and the driver are below it and the
  perfboard is on the right. The gland wall (Y=0, the bottom edge when mounted) has five holes: panel,
  outside strip, inside strip, door contact, spare. A 2 mm weep hole sits at its low corner.
- **Pack wires:** the tray's rim is open at the +X, +Y corner (24 mm of rim removed along each side,
  with 14 mm of clear floor beyond) so the pack's wires and JST plug are not squeezed. If your pack's
  wires leave elsewhere, change `wire_len`, `wire_relief` and the two cuts in `base()`.
- **Orientation:** mount with the gland wall facing down, in shade. Every cable dips below its
  gland before entering.
- **Antenna:** stand it upright along the right wall, away from the battery and the strip cable.

![How the parts sit in the box](fit_layout.png)

## Changing sizes

All board sizes are at the top of `enclosure.scad` (and `enclosure.py`). The charger, driver and
logic board sizes are nominal, so measure yours with calipers and edit them, then re-render the
STLs and the picture (`fit_layout.py` reads its numbers from `enclosure.scad`, and needs matplotlib):

    python3 fit_layout.py
    python3 -m venv .venv && .venv/bin/pip install build123d
    .venv/bin/python enclosure.py stl

## LED channel

`led_channel.scad` is a shallow channel for the LED strip: a body, a slide-in diffuser lid, and two
end caps (one solid, one with a 4.2 mm hole for the strip's cable). Set `part` to body, lid, cap or
cap_cable, and `length` for the piece you want.

| File | Print | Notes |
|------|-------|-------|
| `stl/led_channel_body.stl` | White PETG, floor down, 240 mm | 8 mm tall, 13.2 mm wide, with screw flanges every 100 mm |
| `stl/led_channel_lid.stl` | White PETG, flat, 2 perimeters | 1 mm thick: it is the diffuser. Slides in from the open end |
| `stl/led_channel_cap.stl`, `_cap_cable.stl` | White PETG | Plugs into the end and stops the lid sliding out. Seal with silicone |

The profile is 8 mm tall, about half of a typical aluminium strip channel (15-17 mm). An FCOB strip
is a continuous line of light, so it needs little distance to the diffuser. If hot spots show through
the lid, raise `height` (it is the one number to change; the lid groove moves with it). The strip sits
on the floor, with 2.3 mm between it and the lid. It takes strips up to 10 mm wide (the BTF is 8 mm).
For a longer run, print more pieces and butt them with silicone; set `length` to the real length if
your bed is long enough.

![The channel's cross-section](led_channel_section.png)
