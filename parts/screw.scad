include <../config.scad>

// Cap head screw, head underside at z=0, shank pointing down. Defaults: motor mounting screw.
module Screw(d=screw_d, head_d=screw_head_d, head_h=screw_head_h, L=screw_t_len) {
    color("black") {
        cylinder(h=head_h, d=head_d, $fn=32);
        translate([0, 0, -L])
            cylinder(h=L, d=d, $fn=24);
    }
};

Screw();
