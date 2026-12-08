include <../config.scad>

// Large herringbone gear that presses onto the bearing's outer race.
// Opposite hand to the pinion; at spin 0 a tooth gap faces the pinion at +X.
module RingGear() {
    color("steelblue")
    difference() {
        spur_gear(mod=g_mod, teeth=g2_teeth, thickness=g_thick, helical=-g_helical,
                  herringbone=true, backlash=g_backlash, anchor=BOTTOM, spin=0);
        translate([0, 0, -1])
            cylinder(h=g_thick + 2, d=brg_od + brg_fit, $fn=128);
    }
};

RingGear();
