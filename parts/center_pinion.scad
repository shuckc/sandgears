include <../config.scad>
use <dshaft.scad>

// Straight-cut pinion on the lifted motor's shaft, drives the carriage rack. z=0 is its bottom face.
module CenterPinion() {
    color("goldenrod")
    difference() {
        spur_gear(mod=c_mod, teeth=cp_teeth, thickness=cp_thick, backlash=c_backlash, anchor=BOTTOM);
        translate([0, 0, -1])
            DShaft(cp_thick + 2, shaft_tol);
    }
};

CenterPinion();
