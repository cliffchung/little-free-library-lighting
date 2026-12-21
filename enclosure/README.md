# Printed parts: the electronics box and the LED channel

Everything here is 3D-printed: a gasketed box for the electronics (the battery pack, the bq24074 charger,
the MOSFET driver and the perfboard carrying the XIAO and its radio), and a channel with a diffuser for each
LED strip. The box is 130 x 114 x 34 mm inside, and 160 x 140 x 40 mm outside, with its screw lugs and mounting ears.

## What to print

There are 13 files in `stl/`, in three groups. Print them in this order: the fit coupon, the box, its TPU
seals (all five fit on one plate), then the LED channels. Every file is already oriented for the print bed:
print each one as it is.

### 1. Fit coupon (optional, print it first)

| | File | Count | How to print |
|---|---|---|---|
| <img src="img/print/fit_coupon.png" width="150"> | `stl/fit_coupon.stl` | 1 | PETG. Four small pieces on a 1.6 mm plate: the battery tray and a pocket for each board, in their real places, with no walls or holes. Drop the real boards in to check they fit before you spend hours on the box. Then throw it away. |

### 2. Electronics box

| | File | Count | How to print |
|---|---|---|---|
| <img src="img/print/base.png" width="150"> | `stl/base.stl` | 1 | PETG or ASA, 0.2 mm layers, 4 walls, 25% gyroid, floor down. |
| <img src="img/print/lid.png" width="150"> | `stl/lid.stl` | 1 | The same material. Already flipped: the gasket groove and the platform that holds the battery pack down face up. No supports needed. It has a 2.5 mm drain near one corner; on a lid printed before it, drill one (step 6). |
| <img src="img/print/plate.png" width="150"> | `stl/plate.stl` | 1 | The same material, flat. It covers the panel cable's opening. |
| <img src="img/print/gasket_TPU.png" width="150"> | `stl/gasket_TPU.stl` | 1 | TPU 90A (95A works, stiffer), 100% infill. Wraps over the base's rim: a flat web, a bead under it, and skirts inside and outside the wall. Print it as exported, the lid's side on the bed, skirts up; no supports. |
| <img src="img/print/port_gasket_TPU.png" width="150"> | `stl/port_gasket_TPU.stl` | 1 | TPU 95A, 100% infill. A flat ring between the plate and the wall. |
| <img src="img/print/grommet_TPU.png" width="150"> | `stl/grommet_TPU.stl` | 1 | TPU 95A, flange down. A slit grommet that grips the panel cable. It press-fits the slot and snaps in behind the wall. |
| <img src="img/print/strip_grommet_TPU.png" width="150"> | `stl/strip_grommet_TPU.stl` | 1 | TPU 95A, flange down. For the LED strip's 4 mm cable. |
| <img src="img/print/door_grommet_TPU.png" width="150"> | `stl/door_grommet_TPU.stl` | 1 | TPU 95A, flange down. For the door contact's 3 mm cable. Skip it if you have no door contact. |

### 3. LED channel

Print one set per strip run: two sets if the inside and outside strips are separate pieces. Each body is
240 mm long, so for a longer run print more bodies and lids and butt them end to end with silicone.

| | File | Count per strip | How to print |
|---|---|---|---|
| <img src="img/print/led_channel_body.png" width="150"> | `stl/led_channel_body.stl` | 1 | White PETG, floor down. |
| <img src="img/print/led_channel_lid.png" width="150"> | `stl/led_channel_lid.stl` | 1 | White PETG, flat, 2 perimeters. It's 1 mm thick: it is the diffuser. |
| <img src="img/print/led_channel_cap_cable.png" width="150"> | `stl/led_channel_cap_cable.stl` | 1 | White PETG. The end cap with a 4.2 mm hole, for the end where the cable leaves. |
| <img src="img/print/led_channel_cap.png" width="150"> | `stl/led_channel_cap.stl` | 1 | White PETG. The solid end cap, for the other end. |

### Hardware to buy

| What | How many | Where it goes |
|---|---|---|
| M3 heat-set inserts (Adafruit #4255) | 8 | 4 in the base's corner lugs, 4 in the port bosses |
| M3 x 8 screws | 4 | The lid, through the gasket. Longer ones bottom out in the insert's hole before the lid is tight |
| M3 x 16 screws | 4 | The port plate |
| M2.5 x 8 self-tapping pan-head screws | 6 | The boards: 4 for the charger, 2 for the driver |
| M3 x 6 self-tapping pan-head screws | 2 | The perfboard |
| 2 mm solid silicone cord (O-ring cord), optional | 55 cm | In the lid's groove, pressing a second seal line into the gasket's top |
| No. 6 screws | 2 | Through the box's ears, to mount it |
| M3 flat-head screws | 3 per channel body | The LED channel, through its floor |
| Neutral-cure silicone | 1 tube | The grommets, the panel grommet's slit and the channel's ends |
| Self-adhesive closed-cell foam, 5 mm thick (EVA or neoprene) | about 51 x 45 mm | On the lid's platform, to hold the battery pack down |
| Silica gel pack | 1 | Inside the box |

## Putting the box together

![The box, exploded, with each part numbered](img/box-assembly.svg)

The numbers below match the picture.

1. **Inserts.** With a soldering iron at about 220 °C, press an M3 insert into the top of each of the four
   corner lugs on the base (3), and one into each of the four bosses round the panel opening, from inside
   the box.
2. **Lid gasket.** Press the TPU gasket (2) down over the base's rim (3), bead side down: the inner skirt goes
   inside the wall and the outer skirts outside it, and both grip the wall. Push it down all the way round until the
   web lies flat on the rim and the lugs. Optionally, press 2 mm silicone cord into the lid's groove (1), butting the
   ends together with a dab of sealant: it presses a second seal line into the gasket's top. The gasket lifts the
   lid about 2 mm, so use M3 x 8 screws for the lid and the 5 mm foam pad (step 6).
3. **Boards.** Cut the perfboard to 3 x 5 cm: score it and snap off 20 mm at the end without holes, so you
   keep the end with its two corner holes. Set the battery pack in its tray and screw the boards to their
   posts: the charger with 4 x M2.5 x 8, the driver with 2 x M2.5 x 8, and the perfboard with 2 x M3 x 6.
   The [picture below](#how-the-parts-sit-in-the-box) shows where each goes.
4. **Panel cable.** Slide the plate (5), then the flat gasket (4), onto the panel cable from its plug end.
   Push the plug through the opening in the wall and connect it to the charger. Slide the gasket and plate
   against the wall and tighten the four M3 x 16 screws evenly. Open the slit grommet (6) round the cable
   and push it into the plate's slot. It's a tight fit on purpose: squeeze the barb on its end and keep pushing until
   the barb pops through past the inside of the wall and the flange sits flat on the plate. Then seal the slit with a
   dab of silicone.
5. **Strip and door cables.** Thread each cable through its grommet (7, 8) *before* you solder or connect its
   wires. Press the grommet into its hole from outside: the chamfered inner flange squeezes through. Put a
   dab of silicone round the outside flange.
6. **Close it.** Stick the 5 mm foam pad to the flat face of the platform under the lid. Run the panel cable
   along the left wall, in the lane left of the platform. Drop in a fresh silica gel pack, fit the lid and tighten
   the four M3 x 8 screws evenly, a little at a time in turn, until the gasket's web is squashed all the way round
   and the lid feels firm; don't crush it flat. The platform presses the pad onto the battery pack's top, so the pack stays in its tray
   however the box is mounted; it needs no tape. Tape the thermistor on top of the pack, in the middle (halfway across, halfway back),
   so it lands in the pocket in the platform, and cut the same notch out of the foam pad so the pad doesn't press on
   it. Its legs run back through the channel to the charger.
   If your lid was printed without its drain, drill a 2.5 mm hole through it 11 mm in from the outside edge on two
   sides: the corner that sits over the gland wall's right-hand end (the end nearer the door contact's grommet).

   ![The box cut through the battery pack, lid on](img/pack-hold.svg)
7. **Mount it** under the library floor, in shade: screw the box's floor up against the underside with two No. 6
   screws through the ears, so the **lid faces the ground** and the gland wall (the one with the holes) faces
   sideways. If you can, tilt it a few degrees toward the lid's drain, in the corner by the gland wall and the
   right-hand wall (a washer between the left-hand ear and the floor lowers the right-hand side). Leave a drip loop in each cable, dipping below its grommet
   before it rises into the box, so water runs off the bottom of the loop, not along the cable to the grommet.

## Wiring inside the box

Where every board sits and how each wire runs, to scale. The numbers match the
[wiring table](../README.md#wiring) in the main README; the letters name the parts.

![The wiring in the box, from above](img/wiring-top.svg)

![The wiring in the box, from above the gland wall](img/wiring-3d.svg)

The wires keep to three free spaces, so nothing gets pinched under a board or the lid:

- **The lane between the pack and the charger** (about 5 mm, along the floor). The charger's header faces the
  pack, so wires 1 (LIPO, red), 2 (GND, black), 3 (VBUS, yellow) and the thermistor's legs (4) leave its pins here.
  The thermistor's legs run over the pack to the bead, taped on top of the pack in the lid's pocket.
- **The corridor between the pack and the perfboard.** The fuse holder (1) lies here along the floor. Beside it run
  the yellow panel-sense wire (3) down to the PANEL pad, the ground wire (2) to the ground bus, and the LED strip
  cable (8) from the driver's terminal down to its grommet. The pack's lead (11) climbs out of the tray's open
  corner to the charger's LIPO BATT socket.
- **The lane along the left wall**, beside the lid's platform. The panel cable (10) comes in through the port and
  runs over the pack to the plug in the charger's DC jack.

On the perfboard, the + and ground buses run along its left edge. Wires 5 and 6 run from their top ends to the
driver's GND and V+ pins, through the gap between the perfboard and the driver, and D7's blue wire (7) runs up the
right-hand side to the driver's In pin. The door cable (9) comes in through its grommet straight onto the DOOR
pads. The antenna's lead runs from the radio board to the antenna on the right wall.

This is a suggested routing. Where the pins sit along each board's edge, the fuse holder's size and the small parts'
places are drawn from the wiring diagram, not measured: check against your boards. `render_wiring.py` (Blender,
headless) draws both pictures from `dimensions.py`.

## Putting the LED channel together

![The LED channel, exploded at its cable end](img/channel-assembly.svg)

1. Screw the body (1) to the wood with three flat-head M3 screws through the countersunk holes in its floor.
   The heads sit flush.
2. Stick the strip (2) to the floor over the screw heads, and lead its cable out of the end where it will
   leave.
3. Slide the diffuser lid (3) into the grooves from the open end.
4. Thread the cable through the cap with the hole (4) and plug the cap into that end. Plug the solid cap into
   the other end. Seal both ends with silicone.

## How the parts sit in the box

![How the parts sit in the box](fit_layout.png)

## Design details

The box is built in Blender by `enclosure.py`, from the sizes in `dimensions.py`; the STLs in `stl/` come from it.
Board sizes are at the top of `dimensions.py`: the charger (38.2 x 33), the driver (25.8 x 17.8) and the pack
(66.6 x 55.3 x 18.7) are measured.

### Layout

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
  running down the post behind the box has no way in.
- **Pack hold-down:** a solid platform under the lid, smaller than the pack, has its flat face 2 mm above the pack's
  top (`hold_gap`) on the bare rim, about 4 mm with the gasket, where a 5 mm foam pad squeezes. It sits 6 mm inside the pack's front, back and right edges
  (`hold_inset`) and starts 14 mm from the left wall (`hold_lane`), leaving room for the panel cable to run over the
  pack to the charger. It's notched at the pack's wire corner, like the tray. Print it with ordinary infill.
- **Lid seal:** the gasket wraps over the base's rim, so it fits the printed base and lid as they are. A 1.6 mm web
  (`gasket_t`) the shape of the lid, lugs and all, lies between the lid and the rim. Under it, a 1.2 x 0.6 mm bead
  (`gasket_bead`) presses a line onto the middle of the 3.2 mm wall, where most of the screws' force goes, so it seals
  between the corners too. A 1.2 mm skirt hangs 2.5 mm inside the wall and another 1.8 mm outside it
  (`gasket_skirt`, `gasket_drop`); each overlaps the wall by 0.15 mm (`gasket_grip`), so the gasket grips the rim. Each skirt's free edge is bevelled at 45 degrees, thin at the wall: with the box hanging
  lid-down, that edge is on top, and a square edge would be a ledge where water running down the wall stops right
  beside the seal. On the bevel it slides off. Water that does get under the outer skirt would have to run upward
  over the wall's top and past the bead and the inner skirt. The inner skirt clears the port's bosses and the outer skirt clears the port's plate. The lid's groove is
  left empty, or holds a 2 mm silicone cord. The lid sits about 2 mm higher than on the bare rim: hence M3 x 8
  screws (the lid's counterbore leaves 1.2 mm of lid under the head, the gasket ~2 mm, and the insert's hole is 5.5 mm
  deep) and the 5 mm foam pad.
- **Thermistor pocket:** a 16 x 16 mm pocket in the platform's face (`therm_x`, `therm_y`, `therm_pocket`), 3 mm deep,
  with a 5 mm channel to the platform's back edge for the legs. A bead up to 4 mm thick (`therm_d`, with its tape) lying
  on the pack clears it by 1 mm.
- **Fuse holder:** in the corridor between the pack and the perfboard, beside the strip cable's lane.
- **Openings:** every cable opening is in the gland wall (Y=0, facing sideways when mounted): two round entry holes with snap-in TPU grommets (the LED
  strips as one 8 mm hole for a cable that splits outside the box, and a 7 mm hole for the door contact), the panel port, and a 2 mm
  2 mm hole near the floor, which is a vent once the box hangs lid-down. The drain is a 2.5 mm hole in the lid, the box's
  low side, near the corner by the gland wall and the right wall (`lid_drain`). Set `weep_hole = false` and fill the
  lid's drain with silicone for a fully sealed box, and add silica gel.
- **Orientation:** the box hangs under the library floor, lid down, in shade. The lid joint faces down, so water has to
  run upward to reach the seal, and the gasket's skirts have bevelled edges, so nothing sits on a ledge beside it. Every
  cable dips below its gland
  before entering, so water runs off the bottom of the loop.
- **Antenna:** stand it upright along the right wall, away from the battery and the strip cable.

### The panel cable port

The plug on the panel's cable (the barrel to USB-C adapter) is bigger than a gland can take. So the
gland wall has an 18 x 12 mm rectangular opening, closed by a plate, a gasket and a grommet.

The opening and the plate's slot are both 18 x 12 mm (`port_w`, `port_h`, `slot_w`, `slot_h`) and the cable
is 4 mm (`cable_d`). The plug (about 9 x 16 mm) passes through them. If yours is bigger, enlarge them; the
plate, gasket and grommet follow the same numbers.

### The strip and door entries

The LED strip's entry is a round 8 mm hole for its 4 mm two-wire cable, and the door contact's is 7 mm for its 3 mm
cable (`gland_d`), each with a snap-in TPU grommet. The grommet's bore is 0.4 mm smaller than the cable so it grips
(`strip_cable_d` 4.0 mm, `door_cable_d` 3.0 mm: measure yours and edit them; the hole is the cable plus 4 mm).

### Changing sizes

Edit the numbers in `dimensions.py`, then rebuild the STLs in Blender (headless). With no part names it
builds all nine box parts (`base lid gasket coupon plate port_gasket grommet strip_grommet door_grommet`):

```sh
/Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/enclosure.py              # every part
/Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/enclosure.py -- lid       # just the lid
```

Redraw the layout picture with `python3 fit_layout.py` (it reads `dimensions.py` and needs matplotlib), and
the part pictures and assembly diagrams in `img/` from the new STLs:

```sh
/Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/render_views.py
```

The numbered callouts sit at fixed spots on the picture, so check them if a part moves a lot.
Redraw the wiring pictures the same way, with `enclosure/render_wiring.py`; their labels follow the parts.

### LED channel

`led_channel.py` (Blender, run headless: `/Applications/Blender.app/Contents/MacOS/Blender -b -P enclosure/led_channel.py`) builds a shallow channel for the LED strip: a body, a slide-in diffuser lid, and two
end caps (one solid, one with a 4.2 mm hole for the strip's cable). Edit the numbers at the top
(`length`, `height`, ...) and re-run to rebuild all four STLs. Print one set per strip run, so two sets if the inside
and outside strips are separate pieces.

The body is 8 mm tall and 13.2 mm wide, with no flanges. Its three countersunk M3 holes (x = 6, 120, 234)
go through the floor, under the strip. The end caps plug into the ends and stop the lid sliding out.

The profile is 8 mm tall, about half of a typical aluminium strip channel (15-17 mm). An FCOB strip
is a continuous line of light, so it needs little distance to the diffuser. If hot spots show through
the lid, raise `height` (it is the one number to change; the lid groove moves with it). The strip sits
on the floor, with about 3.6 mm between the floor and the lid. It takes strips up to 10 mm wide (the BTF is 8 mm).
Screw the channel down first (flat-head M3, heads flush in the 2 mm floor), then stick the strip over
the heads; the 6 mm countersinks stay under its 8 mm width. The holes are under the strip, so they are
not sealed: the strip's own cover and the lid keep the weather off the LEDs. For a longer run, print more pieces and butt them with silicone; set `length` to the real length if
your bed is long enough.

![The channel's cross-section](led_channel_section.png)
