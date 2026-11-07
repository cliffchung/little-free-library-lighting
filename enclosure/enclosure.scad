// Little Free Library electronics box. Same design as enclosure.py, for editing in OpenSCAD.
// Set `part` to render one piece: "base", "lid", "gasket" or "coupon".
// X across, Y from the gland wall (Y=0, faces DOWN when mounted) to the top wall, Z up from the floor.
// Sizes marked (nominal) are from shop pages: measure yours with calipers and edit.

part = "base";

// ---- parts (mm) ----
pack    = [66.6, 55.3, 18.7];  // Adafruit #5035
charger = [45.0, 26.0];        // #4755 (nominal)
driver  = [25.4, 17.7];        // #5648: drives both strips
logic   = [72.0, 34.0];        // perfboard with Wio-SX1262 + XIAO (nominal)
clear   = 1.2;                 // clearance per side in every pocket

// ---- box ----
wall = 3.2;
ix = 136; iy = 108; iz = 42;   // inner size
floor_t = 3.0;
lid_t = 3.0;
gland_d = 12.6;                // PG7
gland_z = 22;
gland_x = [19, 45, 71, 97, 123];    // panel, outside strip, inside strip, door contact, spare
gland_keepout = 12;
rt = 1.6;                // the battery tray's rim, OUTSIDE the pack's footprint
wire_len = 24;           // the rim is open this far back from the wire corner (+X, +Y)
wire_relief = 14;        // clear floor beyond the tray at that corner, for the pack's wires and plug
lug = 13;
screw_d = 3.4; insert_d = 4.2; insert_depth = 5.5;   // M3, #4255 insert
groove_w = 2.3; groove_d = 1.6;
ear = 14;

ox = ix + 2*wall; oy = iy + 2*wall;
h = floor_t + iz;
e = 0.1;

module bx(x, y, z, sx, sy, sz) translate([x, y, z]) cube([sx, sy, sz]);
module cz(x, y, z0, d, hh) translate([x, y, z0]) cylinder(d = d, h = hh, $fn = 48);
module cy(x, z, y0, d, hh) translate([x, y0, z]) rotate([-90, 0, 0]) cylinder(d = d, h = hh, $fn = 48);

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
module pocket_slots(x0, y0, w, d) {
    W = w + 2*clear; D = d + 2*clear; X = x0 - clear; Y = y0 - clear;
    for (f = [0.3, 0.7]) {
        bx(X + W*f - 2, Y - 5, -e, 4, 1.8, floor_t + 2*e);
        bx(X + W*f - 2, Y + D + 3.2, -e, 4, 1.8, floor_t + 2*e);
    }
}

px = 3; py = gland_keepout;
pw = pack[0] + 2*clear; pd = pack[1] + 2*clear;
cy0 = py + pd + rt + 6;
dx = px + charger[0] + 2*clear + 8;
lx0 = max(px + pw + rt, dx + driver[0] + 2*clear) + 6;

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
            cy(ix - 8, floor_t + 2, -wall - e, 2, wall + 0.3);   // weep hole
            for (f = [0.3, 0.7]) {
                bx(px + pw*f - 2, py - rt - 4, -e, 4, 1.8, floor_t + 2*e);
                bx(px + pw*f - 2, py + pd + rt + 2.2, -e, 4, 1.8, floor_t + 2*e);
            }
            pocket_slots(px, cy0, charger[0], charger[1]);
            pocket_slots(dx, cy0, driver[0], driver[1]);
            pocket_slots(lx0, py + 4, logic[1], logic[0]);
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

if (part == "base") base();
else if (part == "coupon") base(floor_t + 14);
else if (part == "lid") translate([0, 0, lid_t]) rotate([180, 0, 0]) lid();   // groove up, ready to print
else if (part == "gasket") gasket();
