include <../config.scad>

// Base plate spanning both motors, top face at z=0
module Base() {
    color("burlywood")
    translate([-base_margin, -base_margin, -base_depth])
        cube([2*base_margin + r1, 2*base_margin, base_depth]);
};

Base();
