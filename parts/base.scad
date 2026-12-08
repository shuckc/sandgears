include <../config.scad>
use <profiles.scad>

// Four risers around one motor axis, up to the bracket underside, with an insert hole in each top
module Risers() {
    difference() {
        linear_extrude(bracket_z0)
            RiserFootprint();
        riser_axes_3d()
            translate([0, 0, bracket_z0 - insert_depth])
                cylinder(h=insert_depth + 1, d=insert_d, $fn=32);
    }
}

module riser_axes_3d() {
    for (a = [45, 135, 225, 315])
        rotate(a)
            translate([riser_c, 0, 0])
                children();
}

// Strip around the base of one motor, thickened to support the risers
module Pad() {
    linear_extrude(base_pad_h)
        union() {
            difference() {
                offset(delta=base_pad_w) MotorProfile();
                MotorProfile();
            }
            RiserFootprint();
        }
}

// Base plate spanning both motors, top face at z=0, with four risers per motor on thickened pads
module Base() {
    color("burlywood") {
        translate([-base_margin, -base_margin, -base_depth])
            cube([2*base_margin + r1, 2*base_margin, base_depth]);
        Pad();
        translate([r1, 0, 0])
            Pad();
        Risers();
        translate([r1, 0, 0])
            Risers();
    }
};

Base();
