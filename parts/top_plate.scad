include <../config.scad>
use <profiles.scad>

// Retainer on top of the lifted motor, z=0 is its bottom face. A thin web in the bracket's rim outline (trimmed
// to sit inside the bearing seat's pocket), with bosses round the M3 cap heads. M3 bolts pass through it, the
// bearing seat and the bracket collar lugs into the base risers. Four M3 screws on the motor's 31 mm square clamp
// the plate to the motor, which hangs from it (bosses give 3.8 mm clamped under each head).
// Holds the homing switch: a wall behind it, with two M2 heat-set inserts pushed in from the rear, and a
// hole for the wires, closed all round for strength: on that side the web follows one arc from motor screw boss to
// the next, plate_clip_clr inside the seat's lip, with a bar of plate_hole_bar between the hole and the arc. The
// hole's inner edge (nearest the motor's axle) is the wall's inner face projected along +Y, outside the ring kept round
// the pilot hole, so the web thickens out from the ring with no tight inside corner.
// The two M2 bolts go from the front through the switch's mounting holes, through the wall's floor and into the
// inserts; the body's underside rests on a ledge off the wall.

// Web outline: the bracket's rim outline, with the +X side filled out between the diagonals through the motor screw
// bosses (the lugs' axes), all trimmed to the circle plate_clip_r. The edge there is one arc from lug to lug, running
// on round the lugs' ends, with no inside corner.
module plate_outline2d() {
    R = 2 * plate_clip_r;
    intersection() {
        union() {
            MotorRimOutline2d();
            polygon([[0, 0], [R * cos(-45), R * sin(-45)], [R * cos(45), R * sin(45)]]);
        }
        circle(r=plate_clip_r, $fn=128);
    }
}

module TopPlate() {
    z_sw = sw_z0 - motor_len;          // switch legs' face, in plate coordinates
    x_in = sw_cx - sw_l / 2;           // the wall's inner face, nearest the axle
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
            // wire hole: from the wall's inner face (projected along +Y) out to plate_hole_bar short of the arc, from the
            // wall's side to the motor screw boss
            difference() {
                intersection() {
                    translate([x_in, -sw_w / 2, -1])
                        cube([plate_clip_r - x_in, sw_slot_y1 + sw_w / 2, plate_web_t + 2]);
                    translate([0, 0, -1])
                        cylinder(h=plate_web_t + 2, r=plate_clip_r - plate_hole_bar, $fn=128);
                }
                // the ring round the pilot hole stays whole
                translate([0, 0, -2])
                    cylinder(h=plate_web_t + 4, d=plate_ring_od, $fn=96);
            }
        }
        // switch wall behind the switch (-Y side), with a ledge under the body's rear edge that the body sits on
        // (clear of the legs, which are at the middle of the body's thickness); both stand right down to the motor's
        // surface (z=0), the ledge standing where the wire hole cuts the web
        difference() {
            union() {
                translate([sw_cx - sw_l / 2, -sw_w / 2 - sw_wall_t, 0])
                    cube([sw_l, sw_wall_t, z_sw + sw_h]);
                translate([sw_cx - sw_l / 2, -sw_w / 2 - 0.01, 0])
                    cube([sw_l, sw_ledge + 0.01, z_sw]);
            }
            // chamfer along the top of the rear (-Y) face
            translate([x_in - 1, 0, 0])
                rotate([90, 0, 90])
                    linear_extrude(sw_l + 2)
                        polygon([[-sw_w / 2 - sw_wall_t - 0.01, z_sw + sw_h + 0.01],
                                 [-sw_w / 2 - sw_wall_t + sw_wall_ch + 0.01, z_sw + sw_h + 0.01],
                                 [-sw_w / 2 - sw_wall_t - 0.01, z_sw + sw_h - sw_wall_ch - 0.01]]);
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
