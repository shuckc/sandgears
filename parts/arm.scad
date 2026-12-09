include <../config.scad>
use <profiles.scad>

// One rail of the arm, one piece, printed lying along X. Inner face at y=0, underside at z=0; the
// outer edge is a diamond point that the carriage's skirts hook under. Two M3 bolts (one per end) go
// down from a counterbore in the rail top through the ring gear lip into heat-set inserts in the gear.
module Rail() {
    difference() {
        translate([-arm_half, 0, 0])
            rotate([90, 0, 90])
                linear_extrude(arm_len)
                    RailProfile();
        for (sx = [-1, 1])
            translate([sx * arm_bolt_x, rail_bolt_u, 0]) {
                translate([0, 0, -1])
                    cylinder(h=rail_h + 2, d=screw_d + screw_tol, $fn=24);
                translate([0, 0, rail_h - arm_cb])
                    cylinder(h=arm_cb + 1, d=screw_head_d + screw_tol, $fn=32);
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

// Printing: one rail, as is
module RailPrint() {
    color("slategray")
        Rail();
};

RailPrint();
