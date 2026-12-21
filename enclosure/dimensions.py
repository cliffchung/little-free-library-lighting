"""Every size of the electronics box, in millimetres. Plain Python, no Blender needed.

enclosure.py (Blender) builds the STLs from these numbers, and fit_layout.py draws the layout picture
from them. Edit a number here, then re-run both.

Axes: X across, Y from the gland wall (Y=0) to the back wall; the box hangs lid-down, gland wall sideways, Z up from the floor.
Board sizes are calipered (charger, driver, pack) or planned (the perfboard): edit them to match yours.
"""

# ---- parts ----
pack = [66.6, 55.3, 18.7]      # Adafruit #5035
charger = [38.2, 33.0]         # #4755, measured
driver = [25.8, 17.8]          # #5648, measured: drives both strips
logic = [50.0, 30.0]           # perfboard [length along Y, width along X]: a 3 x 7 cm board cut to 3 x 5 cm, with the XIAO + radio stack (18 x 21) and six small parts
clear = 0.6                    # clearance per side in every pocket
charger_pins = 8.5             # how far the pin headers soldered to the charger stand below its board (0 if you remove them)
driver_pins = 8.5              # the same for the MOSFET driver
logic_tails = 5                # the perfboard stands this tall, so its solder tails hang free: screwed down at its two corner holes
logic_holes = [[3, 3], [27, 3]]          # the two M3 holes at the end you keep, 3 mm in from the corner (typical for a 3 x 7 cm board: measure yours)
logic_pad_corners = [[0, 1], [1, 1]]     # the cut end rests on pads
logic_post_d, logic_pilot_d, logic_pilot_depth = 6, 2.6, 4.4   # posts, and blind pilot holes for M3 x 6 self-tapping screws
pad = 3                        # the corner rest pads are pad x pad
# Mounting holes, from each board's lower-left corner as it sits in the box (from Adafruit's PCB files: 2.5 mm
# holes for M2.5). The charger sits with its USB-C and DC jack toward the left wall, its JST sockets toward the
# perfboard, and its pin header toward the pack. The driver sits above the perfboard, turned 180 degrees so its
# wire terminal faces left (toward where the strip cable arrives) and its 3-pin input faces right; its two holes
# are at the terminal end and its other two corners rest on pads.
charger_holes = [[2.54, 2.54], [2.54, 30.48], [35.56, 30.48], [35.56, 2.54]]
driver_holes = [[2.54, 15.24], [2.54, 2.54]]
driver_pad_corners = [[1, 0], [1, 1]]
# Small corner clips position each board. They are short (bracket_arm along each edge, from the corner) and low
# (bracket_h above the board's top), so they stay clear of the connectors, which sit toward the middle of each edge
# (the charger's USB-C, DC jack and JST sockets, the driver's terminal, the XIAO's USB-C). The screws hold the boards.
bracket_arm = 3.5              # how far each clip runs along an edge from its corner
bracket_h = 1.5                # how far the clips stand above the board's top surface
board_t = 1.6                  # a board's thickness
all_corners = [[0, 0], [0, 1], [1, 0], [1, 1]]
charger_bracket_corners = all_corners
driver_bracket_corners = all_corners
logic_bracket_corners = all_corners
hole_post_d = 4.4              # posts under the holes, as tall as the board's lift (clear of the header's plastic)
pilot_d, pilot_depth = 2.2, 6  # blind pilot holes for M2.5 x 8 self-tapping screws
usb_room = 32                  # free space left of the charger for the panel cable's USB-C plug and a barrel plug in the DC jack
jst_room = 17                  # free space right of the charger for the battery's JST plug, and the strip wires on their way to the driver

# ---- box ----
wall = 3.2
ix, iy, iz = 130, 114, 34      # inner size; iz clears the XIAO + radio stack (about 30 mm from the floor)
floor_t = 3.0
lid_t = 3.0
gland_d = [8, 7]               # the round entry holes: the LED strip cable (8 mm) and the door contact's cable (7 mm): the cable plus 4 mm for the grommet's neck
gland_z = 20
gland_x = [76, 104]            # LED strips (one cable, split outside the box), door contact; each holds a TPU grommet
strip_cable_d = 4.0            # the LED strip's cable: two wires
door_cable_d = 3.0             # the door contact's cable: two wires (measure yours)
gland_keepout = 12
weep_hole = True               # a 2 mm hole in the gland wall, near the box's floor: with the lid facing down that is near the
                               # top, so it is a vent; the drain is lid_drain. Set False for a fully sealed box (add silica gel)
rt = 1.6                       # the battery tray's rim, OUTSIDE the pack's footprint
wire_len = 24                  # the rim is open this far back from the wire corner (+X, +Y)
wire_relief = 14               # clear floor beyond the tray at that corner, for the pack's wires and plug
lug = 13

# ---- the lid holds the pack down ----
# A solid platform under the lid, over the battery pack, stops hold_gap above the pack's top. A 3 mm self-adhesive
# closed-cell foam pad on its flat face fills that gap and squeezes, so the pack stays in its tray whichever way the
# box is mounted, without tape. It is smaller than the pack, so it presses on the pack's top. It starts hold_lane
# from the left wall, leaving a lane for the panel cable, which runs over the pack from the port to the charger, and
# is notched at the pack's wire corner, like the tray.
hold_gap = 2                   # between the platform and the pack's top, on the bare rim; the gasket adds ~2 mm,
                               # so stick 5 mm foam on the platform
hold_inset = 6                 # the platform sits this far inside the pack's outline (front, back and right)
hold_lane = 14                 # the platform's left side is this far from the left wall: the panel cable's lane

# ---- panel cable port: a rectangular opening in the gland wall that the panel cable's plug passes through,
# closed by a cover plate, a flat gasket and a slit TPU grommet that grips the cable ----
port_x = 22                    # centre, across the gland wall
port_w, port_h = 18, 12        # the opening the panel cable's plug passes through
plate_w, plate_h, plate_t, plate_r = 38, 30, 3, 5
plate_screw = [14, 10]         # screw offsets from the port's centre (M3 x 16 into inserts in the bosses)
boss_d, boss_len = 8, 8        # the bosses inside the wall that hold the inserts
port_gasket_t = 1.6
cable_d = 4.0                  # the panel cable
slot_w, slot_h = 18, 12        # the hole in the plate: the plug passes through it; the grommet then fills it
grommet_flange = 1.6
grommet_squeeze = 0.4          # the grommet's body is this much bigger than the slot (both ways): a press fit
grommet_barb = 1.2             # the barb on its inner end stands this far out, and catches on the inside of the wall
screw_d, insert_d, insert_depth = 3.4, 4.2, 5.5   # M3, #4255 insert
groove_w, groove_d = 2.3, 1.6
# The lid's gasket, in TPU 90A, wraps over the base's rim: a flat web the shape of the lid (lugs and all) lies on the
# wall's top, a bead under it presses a line onto the middle of the wall, and skirts hang down inside and outside
# the wall and grip it. The lid sits on the web, so it rides gasket_t + gasket_bead higher than on the bare rim.
gasket_t = 1.6                 # the web
gasket_bead = [1.2, 0.6]       # the bead under the web: width, height
gasket_skirt = 1.2             # the skirts' thickness
gasket_grip = 0.15             # each skirt overlaps the wall by this much, so it grips
gasket_drop = [2.5, 1.8]       # how far the skirts hang below the wall's top: inside (clears the port's bosses),
                               # outside (clears the port's plate)
# The box hangs lid-down under the library floor, so the lid is the lowest surface inside it: a drain in the lid,
# near the corner by the gland wall and the right wall, lets condensation out.
lid_drain = [ix - 8, 8]        # the drain's centre, in the box's inside coordinates
lid_drain_d = 2.5
ear = 14

# ---- derived ----
ox, oy = ix + 2 * wall, iy + 2 * wall
h = floor_t + iz
port_z = floor_t + iz / 2
lugs = [[-wall - lug / 2 + 3, -wall - lug / 2 + 3], [ix + wall + lug / 2 - 3, -wall - lug / 2 + 3],
        [-wall - lug / 2 + 3, iy + wall + lug / 2 - 3], [ix + wall + lug / 2 - 3, iy + wall + lug / 2 - 3]]
ears_x = [-wall - ear / 2 + 2, ix + wall + ear / 2 - 2]
# the layout
px, py = 3, gland_keepout
pw, pd = pack[0] + 2 * clear, pack[1] + 2 * clear
cy0 = py + pd + rt + 5                    # the charger's lower edge
chx = usb_room                            # the charger's left edge
lx0 = 94                                  # the perfboard column, right of the pack's wire room
ly0 = py + 4
drx = lx0 + (logic[1] - driver[0]) / 2    # the driver, above the perfboard
dry = ly0 + logic[0] + 2 * (clear + 1.6) + 2

# The thermistor lies on top of the pack, under the platform. A pocket in the platform's face takes its bead, and a
# channel takes its legs to the platform's back edge, toward the charger's THERM pin. Cut the same notch in the foam pad.
therm_x, therm_y = px + pw / 2, py + pd / 2   # the bead's centre: the middle of the pack
therm_d = 4                    # the bead with its tape: measure yours
therm_pocket = [16, 16]        # the pocket for the bead, across x along Y: room to place it by hand
therm_slot = 5                 # the channel for its two legs


def bt(lift):
    """A clip's height above the floor, for a board lifted by `lift`."""
    return lift + board_t + bracket_h
