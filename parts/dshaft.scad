include <../config.scad>

// D-shaft along +Z, flat on the -X side
module DShaft(len, tol=0) {
    d = shaft_d + tol;
    f = shaft_flat + tol;
    intersection() {
        cylinder(h=len, d=d, $fn=64);
        translate([d/2 - f, -d, 0])
            cube([f + 1, 2*d, len]);
    }
};
