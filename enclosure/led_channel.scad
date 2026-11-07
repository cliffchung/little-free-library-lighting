// Printable LED strip channel for the Little Free Library: a shallow U-channel, a slide-in
// diffuser lid, and end caps (one solid, one with a cable hole). Print the body floor-down and the
// lid flat, in white PETG (the thin lid is the diffuser). Set `part` to render one piece.
//
// The profile is 8 mm tall, about half of a typical aluminium strip channel (15-17 mm): an FCOB
// strip is already a continuous line of light, so it needs little distance to the diffuser.
// Raise `height` if the strip shows hot spots through the lid.

part = "body";          // "body", "lid", "cap" or "cap_cable"

length = 240;           // one printable piece, mm; print several and butt them with silicone
strip_w = 8;            // the strip's width (the BTF FCOB 5 V strip is 8 mm); channel takes up to 10
inner_w = 10;           // inside width
height = 8;             // outside height (the dimension to change)
wall = 1.6;
floor_t = 1.2;
lid_t = 1.0;
lid_clear = 0.15;
groove_depth = 0.8;     // how far the lid slides into each wall
lip = 1.2;              // wall left above the lid groove, holding the lid down
wings = true;           // flat flanges with screw holes along both sides
wing_w = 6;
wing_t = 1.2;
screw_d = 3.4;
screw_every = 100;
cable_d = 4.2;          // the cap's cable hole, for 2-core cable up to 3-3.5 mm
cap_len = 6;
cap_flange = 2;
e = 0.05;

outer_w = inner_w + 2 * wall;
groove_h = lid_t + 2 * lid_clear;
groove_top = height - lip;
groove_bot = groove_top - groove_h;

module body() {
    difference() {
        rotate([90, 0, 90]) linear_extrude(length) {
            difference() {
                union() {
                    translate([-outer_w / 2, 0]) square([outer_w, height]);
                    if (wings) translate([-outer_w / 2 - wing_w, 0]) square([outer_w + 2 * wing_w, wing_t]);
                }
                // cavity below the lid groove, and the opening above it
                translate([-inner_w / 2, floor_t]) square([inner_w, height]);
                translate([-inner_w / 2 - groove_depth, groove_bot]) square([inner_w + 2 * groove_depth, groove_h]);
            }
        }
        if (wings) {
            n = max(2, floor(length / screw_every) + 1);
            for (i = [0 : n - 1]) {
                x = n == 1 ? length / 2 : 6 + i * (length - 12) / (n - 1);
                for (s = [-1, 1]) {
                    y = s * (outer_w / 2 + wing_w / 2);
                    translate([x, y, -e]) cylinder(d = screw_d, h = wing_t + 2 * e, $fn = 32);
                    translate([x, y, wing_t - 1.0]) cylinder(d1 = screw_d, d2 = screw_d + 2.4, h = 1.0 + e, $fn = 32);
                }
            }
        }
    }
}

// The lid slides in from the open end, flat; the print is flat on the bed.
module lid() {
    w = inner_w + 2 * groove_depth - 2 * lid_clear;
    translate([0, -w / 2, 0]) cube([length - 0.4, w, lid_t]);
}

// An end cap: a plug filling the cavity (and the lid groove, so nothing slides out) plus a flange.
module cap(hole) {
    difference() {
        union() {
            // the plug, in the cavity below the lip
            translate([0, -inner_w / 2, floor_t]) cube([cap_len, inner_w, groove_top - floor_t + 0.0]);
            // fills the groove too
            translate([0, -inner_w / 2 - groove_depth + 0.15, groove_bot + 0.1])
                cube([cap_len, inner_w + 2 * groove_depth - 0.3, groove_h - 0.2]);
            // the flange against the channel's end
            translate([-cap_flange, -outer_w / 2, 0]) cube([cap_flange, outer_w, height]);
        }
        if (hole) translate([-cap_flange - e, 0, floor_t + cable_d / 2 + 0.1])
            rotate([0, 90, 0]) cylinder(d = cable_d, h = cap_len + cap_flange + 2 * e, $fn = 32);
    }
}

if (part == "body") body();
else if (part == "lid") lid();
else if (part == "cap") cap(false);
else if (part == "cap_cable") cap(true);
