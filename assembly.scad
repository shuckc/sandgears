include <config.scad>
use <parts/motor.scad>
use <parts/bearing.scad>
use <parts/pinion.scad>
use <parts/ring_gear.scad>
use <parts/base.scad>

echo(str("r1=", r1, "  PCD1=", g1_pcd, "  PCD2=", g2_pcd, "  ratio=", g2_teeth / g1_teeth, ":1"));

Base();

// Lifted motor at the arm's rotation axis, bearing + large gear around it
translate([0, 0, m1_h])
    Motor();
translate([0, 0, g_z]) {
    Bearing();
    RingGear();
}

// Driving motor with pinion
translate([r1, 0, 0]) {
    Motor();
    translate([0, 0, g_z])
        Pinion();
}
