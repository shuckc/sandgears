include <config.scad>
use <parts/screw.scad>
use <placed.scad>

echo(str("r1=", r1, "  PCD1=", g1_pcd, "  PCD2=", g2_pcd, "  ratio=", g2_teeth / g1_teeth, ":1"));

// Riser bolts (M3 cap head, into heat-set inserts in the riser tops): lengths come from config.scad
screw_engage = screw_t_len - (bracket_t - screw_recess);
if (screw_engage > motor_thread)
    echo(str("WARNING: motor screws reach ", screw_engage, " mm into the motor but the thread is ",
             motor_thread, " mm deep; bracket_t - screw_recess must be at least ",
             screw_t_len - motor_thread, " mm"));
echo(str("Riser bolts: lifted motor x4 M3 x 19 (", riser_eng1, " mm into the insert), driving motor x4 M3 x 11 (",
         riser_eng2, " mm); m2_h=", m2_h, " g_z=", g_z));

placed_base();

// Lifted motor at the arm's rotation axis, top plate, bearing + large gear around it
placed_motor1();
placed_top_plate();
placed_bearing_seat();
// screws clamping the plate to the lifted motor
translate([0, 0, m1_h + motor_len])
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, screw_floor])
            Screw();
placed_bearing();
placed_ring_gear();

// Driving motor, hanging from the bracket, with pinion
placed_motor2();
placed_pinion();

// Bracket
placed_bracket();
translate([r1, 0, bracket_z0])
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, bracket_t - screw_recess])
            Screw();

// Riser bolts
for (x = [0, r1], a = [45, 135, 225, 315])
    translate([x, 0, 0])
        rotate(a)
            translate([riser_c, 0, x > 0 ? riser_head2_z : riser_head1_z])
                Screw(L=x > 0 ? riser2_L : riser1_L);

// Radial carriage: pinion on the lifted motor's shaft, arm screwed to the ring gear lip, carriage on the rails.
// arm_angle rotates the arm (with the ring gear); rho is the magnet radius from the centre.
arm_angle = 0;
rho       = rho_mesh;
placed_center_pinion();
placed_switch(rho);
placed_cone(rho);
rotate(arm_angle) {
    placed_arm();
    placed_carriage(rho);
    placed_magnet(rho);
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * arm_bolt_x, sy * arm_bolt_y, lip_top_z + rail_h - arm_cb])
            Screw(L=arm_bolt_L);
}
