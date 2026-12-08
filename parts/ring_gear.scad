include <../config.scad>

// Large herringbone gear that presses onto the bearing's outer race (assembly orientation, z=0 is
// the teeth's bottom face). The bore is L-shaped: a full-size bore for the bearing OD, then a lip on
// top that rests on the outer race face and locates the gear axially.
// Opposite hand to the pinion; at spin 0 a tooth gap faces the pinion at +X.
module RingGear() {
    color("steelblue")
    difference() {
        union() {
            spur_gear(mod=g_mod, teeth=g2_teeth, thickness=g_thick, helical=-g_helical,
                      herringbone=true, backlash=g_backlash, anchor=BOTTOM, spin=0);
            // lip disc above the teeth, kept inside the root circle
            translate([0, 0, g_thick - 0.01])
                cylinder(h=g2_lip_t + 0.01, d=g2_root_d - 1, $fn=128);
        }
        // bearing seat
        translate([0, 0, -1])
            cylinder(h=g_thick + 1, d=brg_od + brg_fit, $fn=128);
        // lip bore
        translate([0, 0, -1])
            cylinder(h=g_thick + g2_lip_t + 2, d=g2_lip_id, $fn=128);
    }
};

// Printing orientation: upside down, lip on the bed
module RingGearPrint() {
    translate([0, 0, g_thick + g2_lip_t])
        rotate([180, 0, 0])
            RingGear();
};

RingGearPrint();
