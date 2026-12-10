include <../config.scad>
use <profiles.scad>

// Bearing seat: sits on the bracket's collar, round the lifted motor, under the top plate; z=0 is its bottom face.
// A disc seat_t thick, with the motor hole and the riser bolts through it (they secure and locate it), carrying an
// annular ledge for the bearing's inner race and a thin lip that locates the bearing bore. The top plate sits in the
// pocket the ledge leaves, level with the ledge. The ledge and lip run unbroken. Four identical lightening windows cut the rest of the disc away, from the
// bracket collar's outline (trimmed as the top plate's is) out to the ring under the ledge. The part has four-fold symmetry;
// the switch wires drop out downwards through the +X window, below the plate's wire hole.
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
        // lightening windows: the disc is only needed under the bracket collar and the top plate (the windows' inner
        // faces are the plate's outline, so they line up with the plate's edge above, on all four sides alike) and as the
        // ring under the ledge, so the rest is cut away
        translate([0, 0, -1])
            linear_extrude(seat_t + 2)
                offset(r=seat_win_r) offset(delta=-seat_win_r)
                    difference() {
                        circle(r=seat_pocket_r - 1, $fn=128);
                        plate_rim_outline2d();
                    }
    }
};

BearingSeat();
