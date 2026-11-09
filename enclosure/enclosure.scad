// Little Free Library electronics box, in OpenSCAD.
// Set `part` to render one piece: "base", "lid", "gasket", "coupon", "plate", "port_gasket", "grommet", "strip_grommet" or "door_grommet".
// X across, Y from the gland wall (Y=0, faces DOWN when mounted) to the top wall, Z up from the floor.
// Board sizes are calipered (charger, driver, pack) or planned (the perfboard): edit them to match yours.

part = "base";

// ---- parts (mm) ----
pack    = [66.6, 55.3, 18.7];  // Adafruit #5035
charger = [38.2, 33.0];        // #4755, measured
driver  = [25.8, 17.8];        // #5648, measured: drives both strips
logic   = [50.0, 30.0];        // perfboard [length along Y, width along X]: a 3 x 7 cm board cut to 3 x 5 cm, with the XIAO + radio stack (18 x 21) and six small parts
clear   = 0.6;                 // clearance per side in every pocket
charger_pins = 8.5;            // how far the pin headers soldered to the charger stand below its board (0 if you remove them)
driver_pins = 8.5;             // the same for the MOSFET driver
logic_tails = 5;               // the perfboard stands this tall, so its solder tails hang free: screwed down at its two corner holes
logic_holes = [[3, 3], [27, 3]];   // the two M3 holes at the end you keep, 3 mm in from the corner (typical for a 3 x 7 cm board: measure yours)
logic_pad_corners = [[0, 1], [1, 1]];   // the cut end rests on pads
logic_post_d = 6; logic_pilot_d = 2.6; logic_pilot_depth = 4.4;   // posts, and blind pilot holes for M3 x 6 self-tapping screws
pad = 3;                       // the corner rest pads are pad x pad
// Mounting holes, from each board's lower-left corner as it sits in the box (from Adafruit's PCB files: 2.5 mm
// holes for M2.5). The charger sits with its USB-C and DC jack toward the left wall, its JST sockets toward the
// perfboard, and its pin header toward the pack. The driver sits above the perfboard, turned 180 degrees so its
// wire terminal faces left (toward where the strip cable arrives) and its 3-pin input faces right; its two holes
// are at the terminal end and its other two corners rest on pads.
charger_holes = [[2.54, 2.54], [2.54, 30.48], [35.56, 30.48], [35.56, 2.54]];
driver_holes = [[2.54, 15.24], [2.54, 2.54]];
driver_pad_corners = [[1, 0], [1, 1]];
// Small corner clips position each board. They are short (bracket_arm along each edge, from the corner) and low
// (bracket_h above the board's top), so they stay clear of the connectors, which sit toward the middle of each edge
// (the charger's USB-C, DC jack and JST sockets, the driver's terminal, the XIAO's USB-C). The screws hold the boards.
bracket_arm = 3.5;             // how far each clip runs along an edge from its corner
bracket_h = 1.5;               // how far the clips stand above the board's top surface
board_t = 1.6;                 // a board's thickness
all_corners = [[0, 0], [0, 1], [1, 0], [1, 1]];
charger_bracket_corners = all_corners;
driver_bracket_corners = all_corners;
logic_bracket_corners = all_corners;
function bt(lift) = lift + board_t + bracket_h;   // a clip's height above the floor, for a board lifted by `lift`
hole_post_d = 4.4;             // posts under the holes, as tall as the board's lift (clear of the header's plastic)
pilot_d = 2.2; pilot_depth = 6; // blind pilot holes for M2.5 x 8 self-tapping screws
usb_room = 32;                 // free space left of the charger for the panel cable's USB-C plug and a barrel plug in the DC jack
jst_room = 17;                 // free space right of the charger for the battery's JST plug, and the strip wires on their way to the driver

// ---- box ----
wall = 3.2;
ix = 130; iy = 114; iz = 34;   // inner size; iz clears the XIAO + radio stack (about 30 mm from the floor)
floor_t = 3.0;
lid_t = 3.0;
gland_d = [8, 7];              // the round entry holes: the LED strip cable (8 mm) and the door contact's cable (7 mm): the cable plus 4 mm for the grommet's neck
gland_z = 20;
gland_x = [76, 104];                 // LED strips (one cable, split outside the box), door contact; each holds a TPU grommet
strip_cable_d = 4.0;                 // the LED strip's cable: two wires
door_cable_d = 3.0;                  // the door contact's cable: two wires (measure yours)
gland_keepout = 12;
weep_hole = true;        // a 2 mm drain in the gland wall's lowest corner; set false for a fully sealed box (add silica gel)
rt = 1.6;                // the battery tray's rim, OUTSIDE the pack's footprint
wire_len = 24;           // the rim is open this far back from the wire corner (+X, +Y)
wire_relief = 14;        // clear floor beyond the tray at that corner, for the pack's wires and plug
lug = 13;

// ---- panel cable port: an oval opening in the gland wall that the panel cable's plug passes through,
// closed by a cover plate, a flat gasket and a slit TPU grommet that grips the cable ----
port_x = 22;               // centre, across the gland wall
port_w = 18; port_h = 12;  // the rectangular opening the panel cable's USB-C plug passes through
plate_w = 38; plate_h = 30; plate_t = 3; plate_r = 5;
plate_screw = [14, 10];      // screw offsets from the port's centre (M3 x 16 into inserts in the bosses)
boss_d = 8; boss_len = 8;  // the bosses inside the wall that hold the inserts
port_gasket_t = 1.6;
cable_d = 4.0;             // the panel cable
slot_w = 18; slot_h = 12;  // the hole in the plate: the plug passes through it; the grommet then fills it
grommet_flange = 1.6;
screw_d = 3.4; insert_d = 4.2; insert_depth = 5.5;   // M3, #4255 insert
groove_w = 2.3; groove_d = 1.6;
ear = 14;

ox = ix + 2*wall; oy = iy + 2*wall;
h = floor_t + iz;
e = 0.1;

module bx(x, y, z, sx, sy, sz) translate([x, y, z]) cube([sx, sy, sz]);
module cz(x, y, z0, d, hh) translate([x, y, z0]) cylinder(d = d, h = hh, $fn = 48);
module cy(x, z, y0, d, hh) translate([x, y0, z]) rotate([-90, 0, 0]) cylinder(d = d, h = hh, $fn = 48);
// A stadium (a rectangle with round ends), w x h, centred, in 2D.
module stadium2d(w, hh) hull() { for (s = [-1, 1]) translate([s * (w - hh) / 2, 0]) circle(d = hh, $fn = 48); }
module roundrect2d(w, hh, r) offset(r = r, $fn = 32) square([w - 2*r, hh - 2*r], center = true);
port_z = floor_t + iz / 2;

lugs = [[-wall - lug/2 + 3, -wall - lug/2 + 3], [ix + wall + lug/2 - 3, -wall - lug/2 + 3],
        [-wall - lug/2 + 3, iy + wall + lug/2 - 3], [ix + wall + lug/2 - 3, iy + wall + lug/2 - 3]];

module lug_body(hh) {
    for (p = [for (l = lugs) l]) {
        cx = p[0] < 0 ? 0 : ix; cy_ = p[1] < 0 ? 0 : iy;
        cz(p[0], p[1], 0, lug, hh);
        bx(min(p[0], cx), min(p[1], cy_), 0, abs(p[0] - cx), abs(p[1] - cy_), hh);
    }
}

// Small corner clips positioning a board. z0 is the floor's height (the coupon's plate is thinner).
module pocket(x0, y0, w, d, tall = 5, z0 = floor_t, lift = 0, corners = [[0, 0], [0, 1], [1, 0], [1, 1]]) {
    W = w + 2*clear; D = d + 2*clear; X = x0 - clear; Y = y0 - clear;
    t = 1.6; arm = bracket_arm;
    // Each bracket is two overlapping bars (they share the corner square), so it is one solid.
    for (cn = corners) {
        sx = cn[0]; sy = cn[1];
        cx = X + sx*W; cy_ = Y + sy*D;
        bx(sx ? cx - arm : cx - t, sy ? cy_ : cy_ - t, z0, arm + t, t, tall + lift);
        bx(sx ? cx : cx - t, sy ? cy_ - arm : cy_ - t, z0, t, arm + t, tall + lift);
    }
    // Four corner pads lift the board by `lift`, so pins or solder tails under it hang free.
    if (lift > 0) for (sx = [0, 1], sy = [0, 1]) bx(sx ? X + W - pad : X, sy ? Y + D - pad : Y, z0, pad, pad, lift);
}

// Posts under a board's mounting holes, as tall as its lift, and their blind pilot holes (cut separately: they
// stop inside the post, so the floor stays sealed). Rest pads for the corners without a hole.
module posts(x0, y0, lift, holes, z0 = floor_t, d = hole_post_d)
    for (hh = holes) translate([x0 + hh[0], y0 + hh[1], z0]) cylinder(d = d, h = lift, $fn = 32);
module pilots(x0, y0, lift, holes, z0 = floor_t, dia = pilot_d, depth = pilot_depth)
    for (hh = holes) translate([x0 + hh[0], y0 + hh[1], z0 + lift - depth]) cylinder(d = dia, h = depth + e, $fn = 24);
module corner_pads(x0, y0, w, d, lift, corners, z0 = floor_t)
    for (cn = corners) bx(x0 - clear + cn[0] * (w + 2*clear - pad), y0 - clear + cn[1] * (d + 2*clear - pad), z0, pad, pad, lift);

// The battery tray: a low rim OUTSIDE the pack (pw x pd already has the clearance), open at the +X end from
// y = py + 10 to the wire corner, and along +Y near that corner.
module tray(z0 = floor_t, rim = 12) {
    difference() {
        bx(px - rt, py - rt, z0, pw + 2*rt, pd + 2*rt, rim);
        bx(px, py, z0 - e, pw, pd, rim + 1);
        bx(px + pw - e, py + 10, z0 - e, rt + 2*e, pd + rt - 10 + e, rim + 1);
        bx(px + pw - wire_len, py + pd - e, z0 - e, wire_len + rt + e, rt + 2*e, rim + 1);
    }
}

px = 3; py = gland_keepout;
pw = pack[0] + 2*clear; pd = pack[1] + 2*clear;
cy0 = py + pd + rt + 5;
chx = usb_room;                          // the charger's left edge
lx0 = 94;                                // the perfboard column, right of the pack's wire room
ly0 = py + 4;
drx = lx0 + (logic[1] - driver[0]) / 2;  // the driver, above the perfboard
dry = ly0 + logic[0] + 2*(clear + 1.6) + 2;

module base(hh = h, features = true) {
    difference() {
        union() {
            difference() {
                bx(-wall, -wall, 0, ox, oy, hh);
                bx(0, 0, floor_t, ix, iy, hh);
            }
            lug_body(hh);
            for (s = [-1, 1]) {
                ex = s < 0 ? -wall - ear/2 + 2 : ix + wall + ear/2 - 2;
                bx(ex - ear/2, oy/2 - wall - 11, 0, ear, 22, 4);
            }
            if (features) {
                // bosses inside the gland wall for the port plate's screw inserts
                for (sx = [-1, 1], sy = [-1, 1])
                    cy(port_x + sx * plate_screw[0], port_z + sy * plate_screw[1], -e, boss_d, boss_len + e);
                tray();
                pocket(chx, cy0, charger[0], charger[1], bt(charger_pins), floor_t, 0, charger_bracket_corners);
                posts(chx, cy0, charger_pins, charger_holes);
                pocket(drx, dry, driver[0], driver[1], bt(driver_pins), floor_t, 0, driver_bracket_corners);
                posts(drx, dry, driver_pins, driver_holes);
                corner_pads(drx, dry, driver[0], driver[1], driver_pins, driver_pad_corners);
                pocket(lx0, ly0, logic[1], logic[0], bt(logic_tails), floor_t, 0, logic_bracket_corners);
                posts(lx0, ly0, logic_tails, logic_holes, floor_t, logic_post_d);
                corner_pads(lx0, ly0, logic[1], logic[0], logic_tails, logic_pad_corners);
            }
        }
        for (p = lugs) cz(p[0], p[1], hh - insert_depth, insert_d, insert_depth + e);
        for (s = [-1, 1]) {
            ex = s < 0 ? -wall - ear/2 + 2 : ix + wall + ear/2 - 2;
            cz(ex, oy/2 - wall, -e, 4.6, 4.4);
            cz(ex, oy/2 - wall, 1.6, 9, 3);
        }
        if (features) {
            for (i = [0 : len(gland_x) - 1]) cy(gland_x[i], gland_z, -wall - e, gland_d[i], wall + 0.3);
            pilots(chx, cy0, charger_pins, charger_holes);
            pilots(drx, dry, driver_pins, driver_holes);
            pilots(lx0, ly0, logic_tails, logic_holes, floor_t, logic_pilot_d, logic_pilot_depth);
            // the port opening, and the screw holes and insert holes at its four corners
            translate([port_x, -wall - e, port_z]) rotate([-90, 0, 0]) linear_extrude(wall + 2*e) roundrect2d(port_w, port_h, 3);
            for (sx = [-1, 1], sy = [-1, 1]) {
                cy(port_x + sx * plate_screw[0], port_z + sy * plate_screw[1], -wall - e, screw_d, wall + 3);
                cy(port_x + sx * plate_screw[0], port_z + sy * plate_screw[1], boss_len - insert_depth, insert_d, insert_depth + e);
            }
            if (weep_hole) cy(ix - 8, floor_t + 2, -wall - e, 2, wall + 0.3);   // weep hole at the lowest point
        }
    }
}

module lid() {
    m = wall/2;
    difference() {
        union() { bx(-wall, -wall, 0, ox, oy, lid_t); lug_body(lid_t); }
        for (p = lugs) { cz(p[0], p[1], -e, screw_d, lid_t + 2*e); cz(p[0], p[1], lid_t - 1.8, 6.4, 2); }
        difference() {   // gasket groove in the underside
            bx(-m - groove_w/2, -m - groove_w/2, -e, ix + 2*m + groove_w, iy + 2*m + groove_w, groove_d + e);
            bx(-m + groove_w/2, -m + groove_w/2, -2*e, ix + 2*m - groove_w, iy + 2*m - groove_w, groove_d + 3*e);
        }
    }
}

module gasket() {
    m = wall/2; gw = groove_w - 0.3;
    difference() {
        bx(-m - gw/2, -m - gw/2, 0, ix + 2*m + gw, iy + 2*m + gw, groove_d + 0.6);
        bx(-m + gw/2, -m + gw/2, -e, ix + 2*m - gw, iy + 2*m - gw, groove_d + 0.8);
    }
}

// The port's cover plate: print flat. The plug passes through the slot, and the grommet then fills it.
module plate() {
    difference() {
        linear_extrude(plate_t) roundrect2d(plate_w, plate_h, plate_r);
        translate([0, 0, -e]) linear_extrude(plate_t + 2*e) roundrect2d(slot_w, slot_h, 3);
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * plate_screw[0], sy * plate_screw[1], -e]) cylinder(d = screw_d, h = plate_t + 2*e, $fn = 32);
    }
}

// A flat TPU ring between the plate and the wall: the seal round the opening.
module port_gasket() {
    linear_extrude(port_gasket_t) difference() {
        roundrect2d(plate_w, plate_h, plate_r);
        roundrect2d(port_w + 2, port_h + 2, 3);
        for (sx = [-1, 1], sy = [-1, 1]) translate([sx * plate_screw[0], sy * plate_screw[1]]) circle(d = screw_d, $fn = 32);
    }
}

// A slit TPU grommet: a flange on the outside, a body that fills the plate's slot, and a cable hole
// with a slit from it to the top edge so it can be fitted round a cable that already has its plug.
// Print it flange down, in TPU 95A, and seal the slit with a dab of neutral-cure silicone.
module grommet() {
    body_len = plate_t + 3;
    difference() {
        union() {
            linear_extrude(grommet_flange) roundrect2d(slot_w + 8, slot_h + 8, 5);
            translate([0, 0, grommet_flange]) linear_extrude(body_len) roundrect2d(slot_w - 0.3, slot_h - 0.3, 3);
        }
        translate([0, 0, -e]) cylinder(d = cable_d - 0.4, h = grommet_flange + body_len + 2*e, $fn = 32);
        translate([-0.3, 0, -e]) cube([0.6, (slot_h + 8) / 2 + e, grommet_flange + body_len + 2*e]);
    }
}

// A snap-in TPU grommet for a round entry hole: an outside flange, a neck that fills the wall, a chamfered
// inside flange so it pushes through, and a bore that grips the cable. Thread the cable through it before
// the wires are connected, press it into the hole from outside, and put a dab of silicone round the flange.
// Print it flange down, in TPU 95A.
module wall_grommet(cable, hd) {
    fl = 1.6;
    difference() {
        union() {
            cylinder(d = hd + 5, h = fl, $fn = 48);
            translate([0, 0, fl]) cylinder(d = hd + 0.3, h = wall, $fn = 48);
            translate([0, 0, fl + wall]) cylinder(d1 = hd + 0.3, d2 = hd + 2.6, h = fl, $fn = 48);
        }
        translate([0, 0, -e]) cylinder(d = cable - 0.4, h = 2*fl + wall + 2*e, $fn = 32);
    }
}

// The fit coupon: four small pieces on a thin plate, with no walls, lugs, ears or holes. The pack's tray (its rim
// cut to 6 mm) and one pocket per board, in their real places. Print it to check the boards before the box.
coupon_t = 1.6;
module coupon() {
    c = coupon_t; t = 1.6; m = 1;
    bx(px - rt, py - rt, 0, pw + 2*rt, pd + 2*rt, c);
    tray(c, 6);
    difference() {
        union() {
            for (b = [[chx, cy0, charger[0], charger[1]], [drx, dry, driver[0], driver[1]], [lx0, ly0, logic[1], logic[0]]])
                bx(b[0] - clear - t - m, b[1] - clear - t - m, 0, b[2] + 2*clear + 2*t + 2*m, b[3] + 2*clear + 2*t + 2*m, c);
            pocket(chx, cy0, charger[0], charger[1], bt(charger_pins), c, 0, charger_bracket_corners);
            posts(chx, cy0, charger_pins, charger_holes, c);
            pocket(drx, dry, driver[0], driver[1], bt(driver_pins), c, 0, driver_bracket_corners);
            posts(drx, dry, driver_pins, driver_holes, c);
            corner_pads(drx, dry, driver[0], driver[1], driver_pins, driver_pad_corners, c);
            pocket(lx0, ly0, logic[1], logic[0], bt(logic_tails), c, 0, logic_bracket_corners);
            posts(lx0, ly0, logic_tails, logic_holes, c, logic_post_d);
            corner_pads(lx0, ly0, logic[1], logic[0], logic_tails, logic_pad_corners, c);
        }
        pilots(chx, cy0, charger_pins, charger_holes, c);
        pilots(drx, dry, driver_pins, driver_holes, c);
        pilots(lx0, ly0, logic_tails, logic_holes, c, logic_pilot_d, logic_pilot_depth);
    }
}

if (part == "base") base();
else if (part == "coupon") coupon();
else if (part == "lid") translate([0, 0, lid_t]) rotate([180, 0, 0]) lid();   // groove up, ready to print
else if (part == "gasket") gasket();
else if (part == "plate") plate();
else if (part == "port_gasket") port_gasket();
else if (part == "grommet") grommet();
else if (part == "strip_grommet") wall_grommet(strip_cable_d, gland_d[0]);
else if (part == "door_grommet") wall_grommet(door_cable_d, gland_d[1]);
