include <../config.scad>
use <profiles.scad>

// Retainer on top of the lifted motor, z=0 is its bottom face. A thin web in the bracket's rim outline (trimmed
// to sit inside the bearing seat's pocket), with bosses round the M3 cap heads. M3 bolts pass through it, the
// bearing seat and the bracket collar lugs into the base risers. Four M3 screws on the motor's 31 mm square clamp
// the plate to the motor, which hangs from it (bosses give 3.8 mm clamped under each head).
module plate_outline2d() {
    intersection() {
        MotorRimOutline2d();
        circle(r=plate_clip_r, $fn=128);
    }
}

module TopPlate() {
    color("mediumpurple")
    difference() {
        union() {
            linear_extrude(plate_web_t)
                plate_outline2d();
            for (a = [45, 135, 225, 315])
                rotate(a)
                    translate([riser_c, 0, 0])
                        cylinder(h=plate_boss_h, d=plate_boss_d, $fn=48);
            // bosses round the motor's M3 screws
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, 0])
                    cylinder(h=plate_m3_boss_h, d=plate_m3_boss_d, $fn=48);
        }
        // pilot boss clearance
        translate([0, 0, -1])
            cylinder(h=plate_boss_h + 2, d=pilot_d + pilot_tol, $fn=64);
        for (a = [45, 135, 225, 315])
            rotate(a)
                translate([riser_c, 0, 0]) {
                    translate([0, 0, -1])
                        cylinder(h=plate_boss_h + 2, d=screw_d + screw_tol, $fn=32);
                    translate([0, 0, plate_boss_h - plate_cb])
                        cylinder(h=plate_cb + 1, d=screw_head_d + screw_tol, $fn=48);
                }
        // motor screws: clearance hole, head counterbore (leaves screw_floor clamped under the head)
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, 0]) {
                translate([0, 0, -1])
                    cylinder(h=plate_m3_boss_h + 2, d=screw_d + screw_tol, $fn=32);
                translate([0, 0, screw_floor])
                    cylinder(h=screw_recess + 1, d=screw_head_d + screw_tol, $fn=48);
            }
    }
};

TopPlate();
