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
