include <../config.scad>
use <profiles.scad>

// Bearing seat: sits on the bracket's collar, round the lifted motor, under the top plate; z=0 is its bottom face.
// A disc seat_t thick, with the motor hole and the riser bolts through it (they secure and locate it), carrying an
// annular ledge for the bearing's inner race and a thin lip that locates the bearing bore. The top plate sits in the
// pocket the ledge leaves, level with the ledge. The ledge and lip run unbroken; a cut through the disc under the top
// plate's wire hole lets the switch wires drop out downwards.
module BearingSeat() {
    color("slategray")
    difference() {
        union() {
            cylinder(h=seat_t, r=seat_r, $fn=128);
            if (seat_lip_h > 0)
                rotate_extrude($fn=128)
                    // chamfered on the outer top edge to ease the bearing's inner race on
                    polygon([[seat_pocket_r, seat_t - 0.01], [seat_r, seat_t - 0.01],
                             [seat_r, seat_t + seat_ledge_t], [seat_lip_r, seat_t + seat_ledge_t],
                             [seat_lip_r, seat_t + seat_ledge_t + seat_lip_h - seat_lip_ch],
                             [seat_lip_r - seat_lip_ch, seat_t + seat_ledge_t + seat_lip_h],
                             [seat_pocket_r, seat_t + seat_ledge_t + seat_lip_h]]);
        }
        // hole encircling the lifted motor, as in the bracket's collar
        translate([0, 0, -1])
            linear_extrude(seat_t + 2)
                MotorProfile(bracket_sq_tol);
        // M3 clearance for the riser bolts
        for (a = [45, 135, 225, 315])
            rotate(a)
                translate([riser_c, 0, -1])
                    cylinder(h=seat_t + 2, d=screw_d + screw_tol, $fn=32);
        // wire drop: through the disc under the plate's wire hole, short of the lip, so the wires leave downwards
        intersection() {
            translate([0, -sw_w / 2, -1])
                cube([seat_r, sw_slot_y1 + sw_w / 2, seat_t + 2]);
            translate([0, 0, -1])
                cylinder(h=seat_t + 2, r=seat_pocket_r - 1, $fn=128);
        }
    }
};

BearingSeat();
