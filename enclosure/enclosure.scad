// Little Free Library electronics box. Same design as enclosure.py, for editing in OpenSCAD.
// Set `part` to render one piece: "base", "lid", "gasket", "coupon", "plate", "port_gasket" or "grommet".
// X across, Y from the gland wall (Y=0, faces DOWN when mounted) to the top wall, Z up from the floor.
// Board sizes are calipered (charger, driver, pack) or planned (the perfboard): edit them to match yours.

part = "base";

// ---- parts (mm) ----
pack    = [66.6, 55.3, 18.7];  // Adafruit #5035
charger = [38.2, 33.0];        // #4755, measured
driver  = [25.8, 17.8];        // #5648, measured: drives both strips
logic   = [50.0, 30.0];        // perfboard [length along Y, width along X]: the XIAO + radio stack (18 x 21) and six small parts; adjustable
clear   = 0.6;                 // clearance per side in every pocket

// ---- box ----
wall = 3.2;
ix = 128; iy = 114; iz = 34;   // inner size; iz clears the XIAO + radio stack (about 30 mm from the floor)
floor_t = 3.0;
lid_t = 3.0;
gland_d = 12.6;                // PG7
gland_z = 20;
gland_x = [68, 90, 112];             // LED strips (one cable, split outside the box), door contact, spare
gland_keepout = 12;
weep_hole = true;        // a 2 mm drain in the gland wall's lowest corner; set false for a fully sealed box (add silica gel)
rt = 1.6;                // the battery tray's rim, OUTSIDE the pack's footprint
wire_len = 24;           // the rim is open this far back from the wire corner (+X, +Y)
wire_relief = 14;        // clear floor beyond the tray at that corner, for the pack's wires and plug
lug = 13;

// ---- panel cable port: an oval opening in the gland wall that the panel cable's plug passes through,
// closed by a cover plate, a flat gasket and a slit TPU grommet that grips the cable ----
port_x = 28;               // centre, across the gland wall
port_w = 40; port_h = 24;  // the opening (a 40 mm circle does not fit the wall's height)
plate_w = 52; plate_h = 36; plate_t = 3; plate_r = 6;
plate_screw = [21, 12.5];    // screw offsets from the port's centre (M3 x 16 into inserts in the bosses)
boss_d = 8; boss_len = 8;  // the bosses inside the wall that hold the inserts
port_gasket_t = 1.6;
cable_d = 4.0;             // the panel cable
slot_w = 20; slot_h = 11;  // the hole in the plate: the plug passes through it; the grommet then fills it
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

// Four corner brackets holding a board, with zip-tie slots through the floor.
module pocket(x0, y0, w, d, tall = 5) {
    W = w + 2*clear; D = d + 2*clear; X = x0 - clear; Y = y0 - clear;
    t = 1.6; arm = 9;
    // Each bracket is two overlapping bars (they share the corner square), so it is one solid.
    for (sx = [0, 1], sy = [0, 1]) {
        cx = X + sx*W; cy_ = Y + sy*D;
        bx(sx ? cx - arm : cx - t, sy ? cy_ : cy_ - t, floor_t, arm + t, t, tall);
        bx(sx ? cx : cx - t, sy ? cy_ - arm : cy_ - t, floor_t, t, arm + t, tall);
    }
}

px = 3; py = gland_keepout;
pw = pack[0] + 2*clear; pd = pack[1] + 2*clear;
cy0 = py + pd + rt + 5;
dx = px + charger[0] + 2*clear + 8;
lx0 = px + pw + rt + wire_relief + 6;   // right of the pack's wire room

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
                // battery tray: a low rim OUTSIDE the pack (pw x pd already has the clearance), open at the
                // +X end from y = py + 10 to the wire corner, and along +Y near that corner
                difference() {
                    bx(px - rt, py - rt, floor_t, pw + 2*rt, pd + 2*rt, 12);
                    bx(px, py, floor_t - e, pw, pd, 13);
                    bx(px + pw - e, py + 10, floor_t - e, rt + 2*e, pd + rt - 10 + e, 13);
                    bx(px + pw - wire_len, py + pd - e, floor_t - e, wire_len + rt + e, rt + 2*e, 13);
                }
                pocket(px, cy0, charger[0], charger[1]);
                pocket(dx, cy0, driver[0], driver[1]);
                pocket(lx0, py + 4, logic[1], logic[0], 6);
            }
        }
        for (p = lugs) cz(p[0], p[1], hh - insert_depth, insert_d, insert_depth + e);
        for (s = [-1, 1]) {
            ex = s < 0 ? -wall - ear/2 + 2 : ix + wall + ear/2 - 2;
            cz(ex, oy/2 - wall, -e, 4.6, 4.4);
            cz(ex, oy/2 - wall, 1.6, 9, 3);
        }
        if (features) {
            for (g = gland_x) cy(g, gland_z, -wall - e, gland_d, wall + 0.3);
            // the port opening, and the screw holes and insert holes at its four corners
            translate([port_x, -wall - e, port_z]) rotate([-90, 0, 0]) linear_extrude(wall + 2*e) stadium2d(port_w, port_h);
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
        translate([0, 0, -e]) linear_extrude(plate_t + 2*e) stadium2d(slot_w, slot_h);
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * plate_screw[0], sy * plate_screw[1], -e]) cylinder(d = screw_d, h = plate_t + 2*e, $fn = 32);
    }
}

// A flat TPU ring between the plate and the wall: the seal round the opening.
module port_gasket() {
    linear_extrude(port_gasket_t) difference() {
        roundrect2d(plate_w, plate_h, plate_r);
        stadium2d(port_w + 2, port_h + 2);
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
            linear_extrude(grommet_flange) stadium2d(slot_w + 8, slot_h + 8);
            translate([0, 0, grommet_flange]) linear_extrude(body_len) stadium2d(slot_w - 0.3, slot_h - 0.3);
        }
        translate([0, 0, -e]) cylinder(d = cable_d - 0.4, h = grommet_flange + body_len + 2*e, $fn = 32);
        translate([-0.3, 0, -e]) cube([0.6, (slot_h + 8) / 2 + e, grommet_flange + body_len + 2*e]);
    }
}

if (part == "base") base();
else if (part == "coupon") base(floor_t + 14);
else if (part == "lid") translate([0, 0, lid_t]) rotate([180, 0, 0]) lid();   // groove up, ready to print
else if (part == "gasket") gasket();
else if (part == "plate") plate();
else if (part == "port_gasket") port_gasket();
else if (part == "grommet") grommet();
