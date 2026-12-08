include <../config.scad>
use <dshaft.scad>

// NEMA 17 stepper centred on its axis, body from z=0, D-shaft pointing up
module Motor(sz=motor_sz, L=motor_len) {
    color("dimgray")
    translate([-sz/2, -sz/2, 0])
        cube([sz, sz, L]);
    color("gray")
    translate([0, 0, L]) {
        cylinder(2, 22/2, 22/2);
        DShaft(shaft_len);
    }
};

Motor();
