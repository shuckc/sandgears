include <../config.scad>
use <profiles.scad>

// Retainer on top of the lifted motor, z=0 is its bottom face. A thin web in the bracket's rim outline (trimmed
// to sit inside the bearing seat's pocket), with bosses round the M3 cap heads. M3 bolts pass through it, the
// bearing seat and the bracket collar lugs into the base risers. Four M3 screws on the motor's 31 mm square clamp
// the plate to the motor, which hangs from it (bosses give 3.8 mm clamped under each head).
// Holds the homing switch: a wall behind it, with two M2 heat-set inserts pushed in from the rear, and a
// hole for the wires, closed all round (a bar of web out to the seat's lip) for strength. The two M2 bolts go from the front through the switch's mounting holes, through the
// wall's floor and into the inserts; the body's underside rests on a ledge off the wall.
module plate_outline2d() {
    intersection() {
        union() {
            MotorRimOutline2d();
            // the web carries on out to the seat's lip round the wire hole, so the hole is enclosed
            translate([motor_sz / 2, -sw_w / 2 - plate_hole_bar])
                square([plate_clip_r, sw_slot_y1 + sw_w + 2 * plate_hole_bar]);
        }
        circle(r=plate_clip_r, $fn=128);
    }
}

module TopPlate() {
    z_sw = sw_z0 - motor_len;          // switch legs' face, in plate coordinates
    color("mediumpurple") {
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
            // wire hole: from the pilot hole out to plate_hole_bar short of the plate's edge, from the wall's side to the motor screw boss
            intersection() {
                translate([0, -sw_w / 2, -1])
                    cube([plate_clip_r, sw_slot_y1 + sw_w / 2, plate_web_t + 2]);
                translate([0, 0, -1])
                    cylinder(h=plate_web_t + 2, r=plate_clip_r - plate_hole_bar, $fn=128);
            }
        }
        // switch wall behind the switch (-Y side), with a ledge under the body's rear edge that the body sits on
        // (clear of the legs, which are at the middle of the body's thickness)
        difference() {
            union() {
                translate([sw_cx - sw_l / 2, -sw_w / 2 - sw_wall_t, plate_web_t - 0.01])
                    cube([sw_l, sw_wall_t, z_sw + sw_h - plate_web_t + 0.01]);
                translate([sw_cx - sw_l / 2, -sw_w / 2 - 0.01, plate_web_t - 0.01])
                    cube([sw_l, sw_ledge + 0.01, z_sw - plate_web_t + 0.01]);
            }
            for (sx = [-1, 1])
                translate([sw_cx + sx * sw_hole_sp / 2, -sw_w / 2 - sw_wall_t - 1, z_sw + sw_hole_z])
                    rotate([-90, 0, 0]) {
                        cylinder(h=1 + m2_insert_len + m2_insert_relief, d=m2_insert_d, $fn=32);
                        cylinder(h=sw_wall_t + 2, d=m2_clear_d, $fn=32);
                    }
        }
    }
};

TopPlate();
