include <../config.scad>
use <profiles.scad>

// Lifted motor axis at the origin, driving motor axis at (r1, 0); z=0 is the bracket's bottom face.
// Around the lifted motor the bracket is a low wall (chamfered hole matching the motor) with a full-height leg at each
// corner up to the bearing seat, which sits on them just below that motor's top face; M3 bolts run through the corner
// legs into the heat-set inserts in the base risers.
module Bracket() {
    color("seagreen")
    difference() {
        union() {
            // wall round the lifted motor, as low as the bridge, with the four corner legs (the riser footprints) standing
            // full height under the bearing seat
            linear_extrude(bridge_t)
                MotorRimOutline2d();
            linear_extrude(collar_h)
                RiserFootprint();
            // bridge, thinner than the rest, hollowed between the two motors
            linear_extrude(bridge_t)
                BridgeOutline2d();
            // plate over the driving motor, as thin as the bridge, with the full-thickness corner legs (the riser footprints,
            // where the cap-head bolts sit) and a boss round each motor screw (clamping the head's 3.8 mm, as on the top plate)
            translate([r1, 0]) {
                linear_extrude(bridge_t)
                    MotorRimOutline2d();
                linear_extrude(bracket_t) {
                    RiserFootprint();
                    for (sx = [-1, 1], sy = [-1, 1])
                        translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2])
                            circle(d=plate_m3_boss_d, $fn=48);
                }
            }
        }
        // hole encircling the lifted motor
        translate([0, 0, -1])
            linear_extrude(collar_h + 2)
                MotorProfile(bracket_sq_tol);

        // M3 clearance through every lug; counterbore only on the driving motor (open to the top
        // plate on the lifted motor)
        for (x = [0, r1])
            translate([x, 0, 0])
                for (a = [45, 135, 225, 315])
                    rotate(a)
                        translate([riser_c, 0, 0]) {
                            translate([0, 0, -1])
                                cylinder(h=collar_h + 2, d=screw_d + screw_tol, $fn=32);
                            if (x > 0)
                                translate([0, 0, bracket_t - riser_cb])
                                    cylinder(h=riser_cb + 1, d=screw_head_d + screw_tol, $fn=48);
                        }

        translate([r1, 0, 0]) {
            // pilot boss / shaft clearance
            translate([0, 0, -1])
                cylinder(h=bracket_t + 2, d=pilot_d + pilot_tol, $fn=64);
            // motor mounting screws: through hole + head counterbore sunk to the centreline
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, 0]) {
                    translate([0, 0, -1])
                        cylinder(h=bracket_t + 2, d=screw_d + screw_tol, $fn=32);
                    translate([0, 0, bracket_t - screw_recess])
                        cylinder(h=screw_recess + 1, d=screw_head_d + screw_tol, $fn=48);
                }
        }
    }
};

Bracket();
