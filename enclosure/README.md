# Electronics box

A 3D-printed, gasketed box for everything at the library: the battery pack, the bq24074 charger,
the MOSFET driver (it runs both LED strips together), and the perfboard carrying the XIAO and its
Wio-SX1262 radio. Inside: 128 x 114 x 34 mm. Outside, with the screw lugs and mounting ears:
158 x 140 x 40 mm.

The model is `enclosure.scad` (OpenSCAD; set `part` to pick a piece). The STLs in `stl/` come from it.
Board sizes are at the top of the file: the charger (38.2 x 33), the driver (25.8 x 17.8) and the pack
(66.6 x 55.3 x 18.7) are measured, and the perfboard (30 x 50) is planned.

![How the parts sit in the box](fit_layout.png)

## What to print

| Part | File | Count | Material and notes |
|------|------|-------|--------------------|
| Fit coupon | `stl/fit_coupon.stl` | 1, first | PETG. Four small pieces on a 1.6 mm plate: the pack's tray and a pocket for each board, with no walls, lugs or holes. Drop the real boards in. |
| Box base | `stl/base.stl` | 1 | PETG or ASA, 0.2 mm layers, 4 walls, 25% gyroid, floor down. |
| Box lid | `stl/lid.stl` | 1 | Same material. Already flipped: print as is, gasket groove facing up. |
| Lid gasket | `stl/gasket_TPU.stl` | 1 | TPU 95A, 100% infill. Presses into the lid's groove (2 mm silicone cord also works). |
| Panel port plate | `stl/plate.stl` | 1 | Same material as the base, flat. |
| Panel port gasket | `stl/port_gasket_TPU.stl` | 1 | TPU 95A, 100% infill. A flat ring between the plate and the wall. |
| Panel cable grommet | `stl/grommet_TPU.stl` | 1 | TPU 95A, flange down. A slit grommet that grips the panel cable. |
| Strip cable grommet | `stl/strip_grommet_TPU.stl` | 1 | TPU 95A, flange down. Snaps into the strip's entry hole; 4.0 mm cable. |
| Door contact grommet | `stl/door_grommet_TPU.stl` | 1 | TPU 95A, flange down. Snaps into the door contact's entry hole; 2.6 mm wires. |

Hardware: 8 M3 heat-set inserts (Adafruit #4255): 4 in the base's lugs and 4 in the port bosses. 4 M3 x 12
screws for the lid and 4 M3 x 16 for the port plate. 6 M2.5 x 8 self-tapping pan-head screws for the boards
(4 for the charger, 2 for the driver). 2 No. 6 screws for the ears. Neutral-cure silicone for the grommet's slit.

## Layout

- **Battery tray:** the pack sits at the left in a low tray whose rim is outside the pack, with
  0.6 mm clearance each side. The rim is open at the +X, +Y corner (24 mm of rim removed along each
  side, 14 mm of clear floor beyond) so the pack's wires and JST plug are not squeezed. If your pack's
  wires leave elsewhere, change `wire_len` and the two cuts in the tray.
- **Charger:** below the pack, screwed down through its four mounting holes onto 8.5 mm posts, so the pin header
  soldered under it hangs free. It faces with its USB-C and DC jack toward the left wall (26 mm of room there for
  the panel cable's USB-C plug), its JST sockets toward the driver (13 mm of room for the battery's plug), and
  its pin header toward the pack.
- **Driver:** right of the charger, screwed down through the two mounting holes at its screw-terminal end, with
  its other two corners on 8.5 mm rest pads. Its terminals face right.
- **Perfboard:** on the right, on four 3 mm corner pads for its solder tails. Stick it down with double-sided
  foam tape. The XIAO's pins plug into the radio board's sockets, as intended.
- **Posts and pads:** each board also sits in four corner brackets. The post height follows `charger_pins` and
  `driver_pins` (measure from the board to the pin tips; 0 if you remove the pins), and the hole positions are
  from Adafruit's PCB files (`charger_holes`, `driver_holes`). The screws' pilot holes stop inside the posts.
- **No holes through the floor.** Nothing is cut through the floor or the three solid walls, so water
  running down the post behind the box has no way in. Press the pack with a strip of closed-cell foam under the lid.
- **Fuse holder:** in the corridor between the pack and the perfboard.
- **Openings:** every opening is in the gland wall (Y=0, the bottom when mounted): two round entry holes with snap-in TPU grommets (the LED
  strips as one cable that splits outside the box, and the door contact), the panel port, and a 2 mm
  weep hole in its lowest corner. Set `weep_hole = false` for a fully sealed box and add silica gel.
- **Orientation:** mount with the gland wall facing down, in shade. Every cable dips below its gland
  before entering, so water runs off the bottom of the loop.
- **Antenna:** stand it upright along the right wall, away from the battery and the strip cable.

## The panel cable port

The plug on the panel's cable (the barrel to USB-C adapter) is bigger than a gland can take. So the
gland wall has a 40 x 24 mm oval opening, closed by a plate, a gasket and a grommet. (A 40 mm circle
does not fit the wall's height.)

1. Press the four inserts into the bosses from inside the box, and set the M3 screws aside.
2. Slide the plate, then the flat gasket, onto the cable over the plug, then push the plug through the
   opening and connect it to the charger.
3. Slide the gasket and plate against the wall and tighten the four M3 x 16 screws evenly.
4. Press the grommet round the cable through its slit and into the plate's slot, then seal the slit
   with a dab of silicone.

The plate's slot is 20 x 11 mm (`slot_w`, `slot_h`) and the cable is 4 mm (`cable_d`). Measure your plug
and enlarge the slot if the plug is bigger than about 18 x 9 mm; the grommet follows the same numbers.

## The strip and door entries

Each is a round 10 mm hole with a snap-in TPU grommet. The grommet's bore is 0.4 mm smaller than the cable so
it grips (`strip_cable_d` 4.0 mm for the LED strip's two-core cable, `door_cable_d` 2.6 mm for the door
contact's wires: measure yours and edit them).

1. Thread the cable through the grommet before the wires are soldered or connected.
2. Press the grommet into the hole from outside: the chamfered inside flange squeezes through.
3. Put a dab of neutral-cure silicone round the outside flange, and leave a drip loop in the cable below it.

## Changing sizes

Edit the numbers at the top of `enclosure.scad`, render the STLs, and redraw the picture with
`python3 fit_layout.py` (it reads its numbers from `enclosure.scad` and needs matplotlib).

## LED channel

`led_channel.scad` is a shallow channel for the LED strip: a body, a slide-in diffuser lid, and two
end caps (one solid, one with a 4.2 mm hole for the strip's cable). Set `part` to body, lid, cap or
cap_cable, and `length` for the piece you want. Print one set per strip run, so two sets if the inside
and outside strips are separate pieces.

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
