include <../config.scad>
use <dshaft.scad>
use <profiles.scad>

// NEMA 17 stepper centred on its axis, body from z=0, D-shaft pointing up
module Motor(L=motor_len) {
    color("dimgray")
    linear_extrude(L)
        MotorProfile();
    color("gray")
    translate([0, 0, L]) {
        cylinder(2, 22/2, 22/2);
        DShaft(shaft_len);
    }
};

Motor();
