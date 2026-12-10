include <../config.scad>

// Homing cone, narrowing upward, flat bottom face at z=0, bore for the shaft, a short vertical wall at the rim.
module Cone() {
    color("orange")
    rotate_extrude($fn=96)
        polygon([[cone_bore / 2, 0], [cone_d_bot / 2, 0], [cone_d_bot / 2, cone_lip], [cone_d_top / 2, cone_h], [cone_bore / 2, cone_h]]);
};

assert(cone_d_top > cone_bore + 2, "Cone: top must leave a wall round the bore");

Cone();
