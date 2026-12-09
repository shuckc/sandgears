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

// Pad round the base of one motor, thickened to support the risers; its outside is the bracket's rim outline,
// so it narrows between the posts
module Pad() {
    linear_extrude(base_pad_h)
        difference() {
            MotorRimOutline2d();
            MotorProfile();
        }
}

// Base plate spanning both motors, top face at z=0, with four risers per motor on thickened pads
// Diagonal slots for M3 screws into an enclosure: four at the corners and two midway along the long sides,
// each base_slot_adj long (plus the screw diameter) along its 45 degree line
module base_slot() {
    hull() {
        for (d = [-1, 1])
            translate([d * base_slot_adj / 2, 0])
                circle(d=base_slot_d, $fn=24);
    }
}

module base_slots2d() {
    xs = [-base_margin + base_slot_inset, base_margin + r1 - base_slot_inset];
    y = base_margin - base_slot_inset;
    for (x = xs, sy = [-1, 1])
        translate([x, sy * y])
            rotate(45 * sy * (x < r1 / 2 ? -1 : 1))
                base_slot();
    for (sy = [-1, 1])
        translate([r1 / 2, sy * y])
            rotate(45 * sy)
                base_slot();
}

module Base() {
    color("burlywood") {
        difference() {
            translate([-base_margin, -base_margin, -base_depth])
                cube([2*base_margin + r1, 2*base_margin, base_depth]);
            translate([0, 0, -base_depth - 1])
                linear_extrude(base_depth + 2)
                    base_slots2d();
        }
        // the bracket's bridge outline echoed on the base, raised bridge_rise above the plate
        translate([0, 0, -0.01])
            linear_extrude(bridge_rise + 0.01)
                difference() {
                    BridgeOutline2d();
                    // keep the motor footprints clear: the bridge strip runs under the collars, not the motors
                    MotorProfile();
                    translate([r1, 0]) MotorProfile();
                }
        Pad();
        translate([r1, 0, 0])
            Pad();
        Risers();
        translate([r1, 0, 0])
            Risers();
    }
};

Base();
