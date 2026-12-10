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
        cylinder(motor_lip_h, motor_lip_d / 2, motor_lip_d / 2);
        DShaft(shaft_len);
    }
    // plug and cable exit: a keep-out block flush with the back face, reaching motor_plug_out beyond the side face
    color("crimson")
    rotate(motor_plug_ang)
        translate([0, -motor_plug_w / 2, 0])
            cube([motor_sz / 2 + motor_plug_out, motor_plug_w, motor_plug_h]);
};

Motor();
