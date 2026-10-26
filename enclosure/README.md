# Electronics box

A 3D-printed, gasketed box for everything at the library: the battery pack, the bq24074
charger, two MOSFET drivers (outside strip, inside strip), and the perfboard carrying the XIAO
and its Wio-SX1262 radio. Outside: 170 x 134 x 45 mm including the screw lugs and mounting ears.
Inside: 140 x 108 x 42 mm.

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

- **Layout** (`layout.png`): battery pack on the left with its open end toward the boards, charger
  and the first driver below it, the second driver in the gap beside the battery, logic board on
  the right. The gland wall (Y=0, the bottom edge when mounted) has five holes: panel, outside
  strip, door contact, inside strip, spare. A 2 mm weep hole sits at its low corner.
- **Orientation:** mount with the gland wall facing down, in shade. Every cable dips below its
  gland before entering.
- **Antenna:** stand it upright along the right wall, away from the battery and the strip cable.

## Changing sizes

All board sizes are at the top of `enclosure.py`. The charger, driver and logic board sizes are
nominal, so measure yours with calipers and edit them, then:

    python3 -m venv .venv && .venv/bin/pip install build123d
    .venv/bin/python enclosure.py stl
