include <../config.scad>

// NEMA 17 outline with chamfered corners, centred on the axis. tol grows it (+) or shrinks it (-).
module MotorProfile(tol=0) {
    h = motor_sz / 2;
    c = motor_chamfer;
    offset(delta=tol / 2)
        polygon([[h - c, h], [-h + c, h], [-h, h - c], [-h, -h + c],
                 [-h + c, -h], [h - c, -h], [h, -h + c], [h, h - c]]);
}

// Run children at each of the four riser bolt axes (diagonals, in the chamfer corners)
module riser_axes() {
    for (a = [45, 135, 225, 315])
        rotate(a)
            translate([riser_c, 0])
                children();
}

// Footprint of one riser / bracket lug: flat face parallel to the motor chamfer
module RiserFootprint() {
    for (a = [45, 135, 225, 315])
        rotate(a)
            translate([riser_u, -riser_w / 2])
                offset(r=riser_round) offset(delta=-riser_round)
                    square([riser_d, riser_w]);
}

// Rail cross-section, y from the rail's inner face outwards, z up from its underside.
// Outer edge is a diamond point, so the carriage's skirts can hook under it.
module RailProfile() {
    polygon([[0, 0], [rail_w, 0], [rail_w + rail_ridge, rail_h / 2], [rail_w, rail_h], [0, rail_h]]);
}

// The strip between the two motors (lifted motor on the axis, driving motor at x=r1): a solid bar each side
// and at the ends round a rounded-rectangle cutout. The bracket's bridge and the raised pad on the base share it.
module BridgeOutline2d() {
    bridge_x0 = motor_sz / 2 + bracket_wall + bridge_bar;
    bridge_hw = bracket_bridge_w / 2 - bridge_bar;
    difference() {
        translate([0, -bracket_bridge_w / 2])
            square([r1, bracket_bridge_w]);
        offset(r=bridge_corner_r) offset(delta=-bridge_corner_r)
            translate([bridge_x0, -bridge_hw])
                square([r1 - 2 * bridge_x0, 2 * bridge_hw]);
    }
}

// Outside contour of the bracket round one motor: the rim (bracket_wall) plus a lug at each corner post.
// The bracket's collar and plate and the base's supporting pad share it, so the pad narrows between the posts
// exactly as the bracket does.
module MotorRimOutline2d() {
    offset(delta=bracket_wall) MotorProfile();
    RiserFootprint();
}
