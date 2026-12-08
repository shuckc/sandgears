include <../config.scad>
use <dshaft.scad>

// Small herringbone gear, D-bore for the motor shaft
module Pinion() {
    color("goldenrod")
    difference() {
        spur_gear(mod=g_mod, teeth=g1_teeth, thickness=g_thick, helical=g_helical,
                  herringbone=true, backlash=g_backlash, anchor=BOTTOM);
        translate([0, 0, -1])
            DShaft(g_thick + 2, shaft_tol);
    }
};

Pinion();
