include <config.scad>
use <parts/screw.scad>
use <placed.scad>

/* [Pose] */
arm_angle = 0;      // [-180:5:180] arm (and ring gear) angle, degrees
rho       = 49.4;   // [-15:0.5:109] magnet radius from the centre, mm (the switch trips at 0; 49.4 is about where the rack's teeth mesh the pinion at rest, rho_mesh in config.scad)
/* [Hidden] */

// Gear angles that follow from the pose. The ring gear turns with the arm; the driving pinion meshes with it, so turns
// the other way, g2_teeth / g1_teeth times as far. The centre pinion's turn relative to the arm moves the carriage along it
// (one revolution is cp_teeth tooth pitches, and the carriage moves outwards as the pinion turns clockwise), so
// its absolute angle is the arm's plus that. All three are zero at arm_angle = 0 with the carriage at rho_mesh, where the
// parts are modelled meshing.
pinion_angle  = -arm_angle * g2_teeth / g1_teeth;
centre_angle  = arm_angle - (rho - rho_mesh) / (cp_pitch * cp_teeth) * 360;

echo(str("r1=", r1, "  PCD1=", g1_pcd, "  PCD2=", g2_pcd, "  ratio=", g2_teeth / g1_teeth, ":1"));
echo(str("kinematics: ", t_steps_per_deg, " Y steps/deg, ", r_steps_per_mm, " X steps/mm, X follows Y by ",
         couple_ratio, " (", g1_teeth, "/", g2_teeth, "), rho drifts ", rho_per_deg, " mm per arm degree with X still, ",
         "rho_home ", rho_home));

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
rotate(arm_angle)
    placed_ring_gear();

// Driving motor, hanging from the bracket, with pinion
placed_motor2();
translate([r1, 0, 0])
    rotate(pinion_angle)
        translate([-r1, 0, 0])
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
// (arm_angle and rho are set at the top of the file)
rotate(centre_angle)
    placed_center_pinion();
placed_switch(rho);
placed_cone(rho);
rotate(arm_angle) {
    placed_arm();
    placed_carriage(rho);
    placed_magnet(rho);
    placed_ball(rho);
    for (sx = [-1, 1], sy = [-1, 1])
        translate([sx * arm_bolt_x, sy * arm_bolt_y, lip_top_z + rail_h - arm_cb])
            Screw(L=arm_bolt_L);
}
