include <../config.scad>
use <profiles.scad>

// Retainer on top of the lifted motor, z=0 is its bottom face.
// Thin web with bosses round the M3 cap heads; the rim is filleted up to a ledge that carries the
// bearing's inner race, and a thin lip locates the bearing bore. M3 bolts pass through the
// bracket collar lugs into the base risers. Four M3 screws on the motor's 31 mm square clamp the plate
// to the motor, which hangs from it (bosses give 3.8 mm clamped under each head).
module plate_profile() {
    r_hole = (pilot_d + pilot_tol) / 2;
    r_f0 = brg_id / 2 - plate_fillet_w;
    n = 12;
    polygon(concat(
        [[r_hole, 0], [plate_flange_r, 0], [plate_flange_r, plate_flange_t], [brg_id / 2, plate_flange_t]],
        // fillet from the ledge back down to the web
        [for (i = [1 : n])
            let (t = i / n)
                [brg_id / 2 - plate_fillet_w * t,
                 plate_flange_t - (plate_flange_t - plate_web_t) * (0.5 - 0.5 * cos(180 * t))]],
        [[r_hole, plate_web_t]]));
}

module TopPlate() {
    color("mediumpurple")
    difference() {
        union() {
            rotate_extrude($fn=128)
                plate_profile();
            if (plate_lip_h > 0)
                rotate_extrude($fn=128)
                    // chamfered on the outer top edge to ease the bearing's inner race on
                    polygon([[plate_cyl_r - plate_lip_w, plate_flange_t - 1],
                             [plate_cyl_r, plate_flange_t - 1],
                             [plate_cyl_r, plate_flange_t + plate_lip_h - plate_lip_ch],
                             [plate_cyl_r - plate_lip_ch, plate_flange_t + plate_lip_h],
                             [plate_cyl_r - plate_lip_w, plate_flange_t + plate_lip_h]]);
            for (a = [45, 135, 225, 315])
                rotate(a)
                    translate([riser_c, 0, 0])
                        cylinder(h=plate_boss_h, d=plate_boss_d, $fn=48);
            // bosses round the motor's M3 screws
            for (sx = [-1, 1], sy = [-1, 1])
                translate([sx * motor_hole_sp / 2, sy * motor_hole_sp / 2, 0])
                    cylinder(h=plate_m3_boss_h, d=plate_m3_boss_d, $fn=48);
        }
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
