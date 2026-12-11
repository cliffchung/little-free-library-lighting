# Electronics box

A 3D-printed, gasketed box for everything at the library: the battery pack, the bq24074 charger,
the MOSFET driver (it runs both LED strips together), and the perfboard carrying the XIAO and its
Wio-SX1262 radio. Inside: 130 x 114 x 34 mm. Outside, with the screw lugs and mounting ears:
160 x 140 x 40 mm.

The model is `enclosure.scad` (OpenSCAD; set `part` to pick a piece). The STLs in `stl/` come from it.
Board sizes are at the top of the file: the charger (38.2 x 33), the driver (25.8 x 17.8) and the pack
(66.6 x 55.3 x 18.7) are measured. The perfboard is a 3 x 7 cm board cut to 3 x 5 cm: score it and snap off
20 mm at the end without holes, so you keep the end with its two corner holes.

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
| Strip cable grommet | `stl/strip_grommet_TPU.stl` | 1 | TPU 95A, flange down. Snaps into the strip's 8 mm entry hole; 4 mm cable. |
| Door contact grommet | `stl/door_grommet_TPU.stl` | 1 | TPU 95A, flange down. Snaps into the door contact's 7 mm entry hole; 3 mm cable. |

Hardware: 8 M3 heat-set inserts (Adafruit #4255): 4 in the base's lugs and 4 in the port bosses. 4 M3 x 12
screws for the lid and 4 M3 x 16 for the port plate. 6 M2.5 x 8 self-tapping pan-head screws for the boards
(4 for the charger, 2 for the driver) and 2 M3 x 6 self-tapping pan-head screws for the perfboard. 2 No. 6 screws for the ears. Neutral-cure silicone for the grommet's slit.

## Layout

- **Battery tray:** the pack sits at the left in a low tray whose rim is outside the pack, with
  0.6 mm clearance each side. The rim is open at the +X, +Y corner (24 mm of rim removed along each
  side, 14 mm of clear floor beyond) so the pack's wires and JST plug are not squeezed. If your pack's
  wires leave elsewhere, change `wire_len` and the two cuts in the tray.
- **Charger:** above the pack's row, screwed down through its four mounting holes onto 8.5 mm posts, so the pin
  header soldered under it hangs free. Its USB-C and DC jack face the left wall, with 32 mm of free space for
  the panel cable's USB-C plug (or a barrel plug in the DC jack). Its JST sockets face the perfboard, with 17 mm
  for the battery's plug and the strip wires on their way to the driver. Its pin header faces the pack.
- **Driver:** above the perfboard, screwed down through its two mounting holes, with its other two corners
  on 8.5 mm rest pads. It is turned so its wire terminal faces left, where the strip cable arrives, and its 3-pin
  input faces right.
- **Perfboard:** on the right, screwed down through the two corner holes at one end (M3 x 6 self-tapping into
  5 mm posts), with its cut end resting on two 5 mm pads. The posts and pads lift it so its solder tails hang
  free. The XIAO's pins plug into the radio board's sockets, as intended. The stack leaves about 4 mm to the lid,
  an estimate until the radio board is stacked on the XIAO.
- **Posts and small clips:** the screws hold each board, and four small corner clips position it: each runs
  3.5 mm along an edge from the corner and stands 1.5 mm above the board, so they stay clear of the connectors
  (USB-C, DC jack, JST sockets, the driver's terminal, the XIAO's USB-C) toward the middle of each edge
  (`bracket_arm`, `bracket_h`). The post height follows `charger_pins`
  and `driver_pins` (measure from the board to the pin tips; 0 if you remove the pins), and the hole positions are
  from Adafruit's PCB files (`charger_holes`, `driver_holes`) and your perfboard's (`logic_holes`). The screws'
  pilot holes stop inside the posts, so the floor stays sealed.
- **No holes through the floor.** Nothing is cut through the floor or the three solid walls, so water
  running down the post behind the box has no way in. Press the pack with a strip of closed-cell foam under the lid.
- **Fuse holder:** in the corridor between the pack and the perfboard, beside the strip cable's lane.
- **Openings:** every opening is in the gland wall (Y=0, the bottom when mounted): two round entry holes with snap-in TPU grommets (the LED
  strips as one 8 mm hole for a cable that splits outside the box, and a 7 mm hole for the door contact), the panel port, and a 2 mm
  weep hole in its lowest corner. Set `weep_hole = false` for a fully sealed box and add silica gel.
- **Orientation:** mount with the gland wall facing down, in shade. Every cable dips below its gland
  before entering, so water runs off the bottom of the loop.
- **Antenna:** stand it upright along the right wall, away from the battery and the strip cable.

## The panel cable port

The plug on the panel's cable (the barrel to USB-C adapter) is bigger than a gland can take. So the
gland wall has an 18 x 12 mm rectangular opening, closed by a plate, a gasket and a grommet.

1. Press the four inserts into the bosses from inside the box, and set the M3 screws aside.
2. Slide the plate, then the flat gasket, onto the cable over the plug, then push the plug through the
   opening and connect it to the charger.
3. Slide the gasket and plate against the wall and tighten the four M3 x 16 screws evenly.
4. Press the grommet round the cable through its slit and into the plate's slot, then seal the slit
   with a dab of silicone.

The opening and the plate's slot are both 18 x 12 mm (`port_w`, `port_h`, `slot_w`, `slot_h`) and the cable
is 4 mm (`cable_d`). The plug (about 9 x 16 mm) passes through them. If yours is bigger, enlarge them; the
plate, gasket and grommet follow the same numbers.

## The strip and door entries

The LED strip's entry is a round 8 mm hole for its 4 mm two-wire cable, and the door contact's is 7 mm for its 3 mm
cable (`gland_d`), each with a snap-in TPU grommet. The grommet's bore is 0.4 mm smaller than the cable so it grips
(`strip_cable_d` 4.0 mm, `door_cable_d` 3.0 mm: measure yours and edit them; the hole is the cable plus 4 mm).

1. Thread the cable through the grommet before the wires are soldered or connected.
2. Press the grommet into the hole from outside: the chamfered inside flange squeezes through.
3. Put a dab of neutral-cure silicone round the outside flange, and leave a drip loop in the cable below it.

## Changing sizes

Edit the numbers at the top of `enclosure.scad`, render the STLs, and redraw the picture with
`python3 fit_layout.py` (it reads its numbers from `enclosure.scad` and needs matplotlib).

## LED channel

`led_channel.py` (Blender, run headless: `/Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/led_channel.py`) builds a shallow channel for the LED strip: a body, a slide-in diffuser lid, and two
end caps (one solid, one with a 4.2 mm hole for the strip's cable). Edit the numbers at the top
(`length`, `height`, ...) and re-run to rebuild all four STLs. Print one set per strip run, so two sets if the inside
and outside strips are separate pieces.

| File | Print | Notes |
|------|-------|-------|
| `stl/led_channel_body.stl` | White PETG, floor down, 240 mm | 8 mm tall, 13.2 mm wide, no flanges. Three countersunk M3 holes (x = 6, 120, 234) go through the floor, under the strip |
| `stl/led_channel_lid.stl` | White PETG, flat, 2 perimeters | 1 mm thick: it is the diffuser. Slides in from the open end |
| `stl/led_channel_cap.stl`, `_cap_cable.stl` | White PETG | Plugs into the end and stops the lid sliding out. Seal with silicone |

The profile is 8 mm tall, about half of a typical aluminium strip channel (15-17 mm). An FCOB strip
is a continuous line of light, so it needs little distance to the diffuser. If hot spots show through
the lid, raise `height` (it is the one number to change; the lid groove moves with it). The strip sits
on the floor, with about 3.6 mm between the floor and the lid. It takes strips up to 10 mm wide (the BTF is 8 mm).
Screw the channel down first (flat-head M3, heads flush in the 2 mm floor), then stick the strip over
the heads; the 6 mm countersinks stay under its 8 mm width. The holes are under the strip, so they are
not sealed: the strip's own cover and the lid keep the weather off the LEDs. For a longer run, print more pieces and butt them with silicone; set `length` to the real length if
your bed is long enough.

![The channel's cross-section](led_channel_section.png)
