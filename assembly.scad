include <config.scad>
use <parts/motor.scad>
use <parts/bearing.scad>
use <parts/pinion.scad>
use <parts/ring_gear.scad>
use <parts/base.scad>
use <parts/bracket.scad>
use <parts/top_plate.scad>
use <parts/screw.scad>
use <parts/center_pinion.scad>
use <parts/arm.scad>
use <parts/carriage.scad>
use <parts/magnet.scad>

echo(str("r1=", r1, "  PCD1=", g1_pcd, "  PCD2=", g2_pcd, "  ratio=", g2_teeth / g1_teeth, ":1"));

// M4 bolt lengths: heads bear at the top plate / bracket, shank ends 1 mm short of the insert bottom
plate_top    = m1_h + motor_len + plate_boss_h;
bolt1_head_z = plate_top - plate_cb;
bolt2_head_z = bracket_z0 + bracket_t - m4_recess;
bolt_end_z   = bracket_z0 - insert_depth + 1;
bolt1_L = ceil(bolt1_head_z - bolt_end_z);
bolt2_L = ceil(bolt2_head_z - bolt_end_z);
screw_engage = screw_t_len - (bracket_t - screw_recess);
if (screw_engage > motor_thread)
    echo(str("WARNING: motor screws reach ", screw_engage, " mm into the motor but the thread is ",
             motor_thread, " mm deep; bracket_t - screw_recess must be at least ",
             screw_t_len - motor_thread, " mm"));
echo(str("M4 bolts: lifted motor x4 M4x", bolt1_L, ", driving motor x4 M4x", bolt2_L,
         "; m2_h=", m2_h, " g_z=", g_z));

Base();

// Lifted motor at the arm's rotation axis, top plate, bearing + large gear around it
translate([0, 0, m1_h])
    Motor();
translate([0, 0, m1_h + motor_len])
    TopPlate();
translate([0, 0, g_z]) {
    Bearing();
    RingGear();
}

// Driving motor, hanging from the bracket, with pinion
translate([r1, 0, m2_h])
    Motor();
translate([r1, 0, g_z])
    Pinion();

// Bracket
translate([0, 0, bracket_z0])
    Bracket();
translate([r1, 0, bracket_z0])
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, bracket_t - screw_recess])
            Screw();

// M4 bolts
for (x = [0, r1], a = [45, 135, 225, 315])
    translate([x, 0, 0])
        rotate(a)
            translate([riser_c, 0, x > 0 ? bolt2_head_z : bolt1_head_z])
                Screw(d=m4_d, head_d=m4_head_d, head_h=m4_head_h, L=x > 0 ? bolt2_L : bolt1_L);

// Radial carriage: pinion on the lifted motor's shaft, arm screwed to the ring gear lip, carriage on the rails.
// arm_angle rotates the arm (with the ring gear); rho is the magnet radius from the centre.
arm_angle = 0;
rho       = rack_teeth * cp_pitch / 2 - rack_c1 + (rack_teeth % 2 == 1 ? cp_pitch / 2 : 0);   // demo position where the rack teeth line up with the pinion at spin 0
translate([0, 0, cp_z0])
    CenterPinion();
rotate(arm_angle) {
    translate([0, 0, lip_top_z])
        Arm();
    translate([rho, 0, car_z0]) {
        Carriage();
        translate([0, 0, car_plate_t - magnet_pocket])
            Magnet();
    }
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * arm_bolt_x, sy * arm_bolt_y, lip_top_z + rail_h - arm_cb])
            Screw(L=arm_bolt_L);
}
