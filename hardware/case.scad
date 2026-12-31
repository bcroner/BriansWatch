// SPDX-License-Identifier: AGPL-3.0-or-later
// BriansWatch case. Sizes come from watch.json by way of params.scad.
//   openscad -D 'part="body"' -o body.stl hardware/case.scad
//   openscad -D 'part="back"' -o back.stl hardware/case.scad
// Lies face down: z = 0 is the front of the glass, z = thick is the skin side.
include <params.scad>
part = "both";   // "body", "back" or "both"
$fn = 64;

module plate(w, h, r, t) {
    linear_extrude(t) offset(r) square([w - 2 * r, h - 2 * r], center = true);
}

inner_w = outer_w - 2 * wall;
inner_h = outer_h - 2 * wall;
inner_r = corner_radius - wall;
lip     = 0.8;                       // ledge the glass and the back rest on
back_z  = thick - back_t;
mid_z   = thick / 2;
lug_t   = 3.0;                       // width of each strap lug
lug_d   = 4.6;

module lug(sx, sy) {
    x = sx * (strap_w / 2 + fit_gap + lug_t / 2);
    bar_z = thick - lug_d / 2;
    difference() {
        hull() {
            translate([x, sy * (outer_h / 2 + lug_reach - lug_d / 2), bar_z])
                rotate([0, 90, 0]) cylinder(d = lug_d, h = lug_t, center = true);
            // rooted deep, because the case corners curve away; body() trims the inside
            translate([x, sy * (outer_h / 2 - wall), mid_z + 0.8])
                cube([lug_t, 2 * wall, thick - 4], center = true);
        }
        // blind hole for the spring bar, open on the strap side only
        translate([x - sx * lug_t / 2, sy * (outer_h / 2 + lug_reach - lug_d / 2), bar_z])
            rotate([0, 90, 0]) cylinder(d = spring_bar_d, h = 2 * (lug_t - 1), center = true);
    }
}

module body() {
    difference() {
        union() {
            plate(outer_w, outer_h, corner_radius, thick);
            for (sx = [-1, 1], sy = [-1, 1]) lug(sx, sy);
        }
        // glass pocket, main cavity, back pocket
        translate([0, 0, -1]) plate(inner_w, inner_h, inner_r, glass_t + 1);
        translate([0, 0, -1]) plate(inner_w - 2 * lip, inner_h - 2 * lip, inner_r - lip, thick + 2);
        translate([0, 0, glass_t + 1]) plate(inner_w, inner_h, inner_r, back_z - glass_t - 2);
        translate([0, 0, back_z]) plate(inner_w, inner_h, inner_r, back_t + 1);
        // crown shaft and side button, on the right-hand side
        translate([outer_w / 2, -outer_h * 0.2, mid_z]) rotate([0, 90, 0])
            cylinder(d = crown_hole_d, h = 4 * wall, center = true);
        translate([outer_w / 2, outer_h * 0.16, mid_z])
            cube([4 * wall, button_len, button_wid], center = true);
    }
}

module back() {
    difference() {
        plate(inner_w - 2 * fit_gap, inner_h - 2 * fit_gap, inner_r - fit_gap, back_t);
        translate([0, 0, -1]) cylinder(d = sensor_window_d, h = back_t + 2);
    }
}

if (part == "body") body();
else if (part == "back") back();
else { body(); translate([outer_w + 12, 0, 0]) back(); }
