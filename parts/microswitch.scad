include <../config.scad>

// WK1-X micro switch, legs bent toward -Y, straight lever. Body centred on x and y, legs' face at z=0,
// pivot at the body's -X end. h is the lever tip's height above the legs' face (free, or sw_op_h).
module Microswitch(h=sw_free_h) {
    x0 = -sw_l / 2;
    px = x0 + sw_pivot_in;                   // lever pivot
    color("dimgray")
    difference() {
        translate([x0, -sw_w / 2, 0])
            cube([sw_l, sw_w, sw_h]);
        for (sx = [-1, 1])
            translate([sx * sw_hole_sp / 2, 0, sw_hole_z])
                rotate([90, 0, 0])
                    cylinder(h=sw_w + 2, d=sw_hole_d, center=true, $fn=24);
    }
    // legs: down, then out toward -Y
    color("silver")
    for (x = [-sw_leg_sp, 0, sw_leg_sp])
        translate([x - sw_leg_w / 2, 0, 0]) {
            translate([0, -sw_leg_t / 2, -sw_leg_drop])
                cube([sw_leg_w, sw_leg_t, sw_leg_drop + 0.01]);
            translate([0, -sw_w / 2 - sw_leg_out, -sw_leg_drop])
                cube([sw_leg_w, sw_w / 2 + sw_leg_out, sw_leg_t]);
        }
    // lever
    color("silver")
    translate([px, -sw_lever_w / 2, sw_h])
        rotate([0, -sw_lever_ang(h), 0])
            cube([sw_lever_len, sw_lever_w, sw_lever_t]);
};

Microswitch();
