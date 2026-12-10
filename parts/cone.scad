include <../config.scad>

// Homing cone, narrowing upward, flat bottom face at z=0, bore for the shaft, a short vertical wall at the rim.
// A sleeve runs down the shaft from the bottom face (z < 0), guiding the cone's slide.
module Cone() {
    ri = cone_bore / 2;
    color("orange")
    rotate_extrude($fn=96)
        polygon([[ri, -cone_sleeve_h], [ri + cone_sleeve_wall, -cone_sleeve_h], [ri + cone_sleeve_wall, 0],
                 [cone_d_bot / 2, 0], [cone_d_bot / 2, cone_lip], [cone_d_top / 2, cone_h], [ri, cone_h]]);
};

// Printing orientation: upside down, the cone's flat top on the bed and the sleeve up (the slope is a 58 degree overhang, 2 mm tall)
module ConePrint() {
    translate([0, 0, cone_h])
        rotate([180, 0, 0])
            Cone();
};

assert(cone_d_top > cone_bore + 2, "Cone: top must leave a wall round the bore");

ConePrint();
