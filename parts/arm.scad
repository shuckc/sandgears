include <../config.scad>

// Arm across the ring gear: two independent rails either side of a channel for the pinion and rack
// (print two). Each rail end has a foot outside the rail that screws down onto the ring gear lip.
// z=0 is the underside, x along the arm. Shown here as the pair in assembly position.
module Rail() {
    difference() {
        union() {
            translate([-arm_half, 0, 0])
                cube([2 * arm_half, rail_w, rail_h]);
            for (sx = [-1, 1])
                translate([sx > 0 ? arm_half - arm_foot_l : -arm_half, rail_w - 1, 0])
                    cube([arm_foot_l, arm_foot_w + 1, arm_foot_t]);
        }
        for (sx = [-1, 1], x = arm_screw_x)
            translate([sx * x, arm_screw_y - arm_hw, 0]) {
                translate([0, 0, -1])
                    cylinder(h=arm_foot_t + 2, d=screw_d + screw_tol, $fn=24);
                translate([0, 0, arm_foot_t - arm_screw_cb])
                    cylinder(h=arm_screw_cb + 1, d=screw_head_d + screw_tol, $fn=32);
            }
    }
};

// Both rails in assembly position, +Y rail and its mirror
module Arm() {
    color("slategray") {
        translate([0, arm_hw, 0])
            Rail();
        mirror([0, 1, 0])
            translate([0, arm_hw, 0])
                Rail();
    }
};

// Printing: one rail
module RailPrint() {
    color("slategray")
        Rail();
};

RailPrint();
