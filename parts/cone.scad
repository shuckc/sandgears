include <../config.scad>

// Homing disk: a flat disk with a sleeve down the shaft from its bottom face (z < 0), guiding the slide. Bottom
// face of the disk at z=0, bore for the shaft.
module Cone() {
    ri = cone_bore / 2;
    color("orange")
    rotate_extrude($fn=96)
        polygon([[ri, -cone_sleeve_h], [ri + cone_sleeve_wall, -cone_sleeve_h], [ri + cone_sleeve_wall, 0],
                 [cone_d / 2, 0], [cone_d / 2, cone_h], [ri, cone_h]]);
};

// Printing orientation: upside down, the disk's flat top on the bed and the sleeve up
module ConePrint() {
    translate([0, 0, cone_h])
        rotate([180, 0, 0])
            Cone();
};

assert(cone_d > cone_bore + 2 * cone_sleeve_wall, "Disk must be wider than its sleeve");

ConePrint();
