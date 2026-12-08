include <../config.scad>

// Bearing 80x100x10, flat, bottom face at z=0
module Bearing() {
    color("silver")
    difference() {
        cylinder(h=brg_w, d=brg_od, $fn=128);
        translate([0,0,-1])
        cylinder(h=brg_w+2, d=brg_id, $fn=128);
    }
};

Bearing();
