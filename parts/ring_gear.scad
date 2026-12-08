include <../config.scad>

// Large herringbone gear that presses onto the bearing's outer race (assembly orientation, z=0 is
// the teeth's bottom face). The bore is L-shaped: a full-size bore for the bearing OD, then a lip on
// top that rests on the outer race face and locates the gear axially. The lip has the full tooth outline.
// Opposite hand to the pinion; at spin 0 a tooth gap faces the pinion at +X.
module ring_gear_teeth() {
    spur_gear(mod=g_mod, teeth=g2_teeth, thickness=g_thick, helical=-g_helical,
              herringbone=true, backlash=g_backlash, anchor=BOTTOM, spin=0);
}

// Lightening window between the hub and the rim: an annular sector `deg` degrees wide, centred on the
// +X axis. Rotate it into place; mirror it for the other sides.
module ring_window2d(deg) {
    r0 = brg_od / 2 + brg_fit / 2 + ring_hub_w;
    r1 = g2_root_d / 2 - ring_rim_w;
    h = deg / 2;
    R = 2 * r1;
    offset(r=ring_window_r) offset(delta=-ring_window_r)
        intersection() {
            difference() {
                circle(r=r1, $fn=180);
                circle(r=r0, $fn=180);
            }
            polygon([[0, 0], [R * cos(h), -R * sin(h)], [R * cos(h), R * sin(h)]]);
        }
}

// All the windows. Either side of the X axis (the arm bolts, and the pinion mesh at 0 degrees) stays solid
// except for a slot between each pair of bolts; the top and bottom arcs are windows split by a spoke.
module ring_windows2d() {
    span = 90 - ring_solid_deg - ring_spoke_deg / 2;     // window edge to spoke edge
    mid = ring_solid_deg + span / 2;
    for (mx = [0, 1])
        mirror([mx, 0])
            for (my = [0, 1])
                mirror([0, my])
                    rotate(mid)
                        ring_window2d(span);
    // between each pair of arm bolts
    for (mx = [0, 1])
        mirror([mx, 0])
            ring_window2d(ring_slot_deg);
}

module RingGear() {
    color("steelblue")
    difference() {
        union() {
            ring_gear_teeth();
            // lip above the teeth: the exact tooth outline at the gear's top face, extruded straight up,
            // so it runs right out to the teeth and leaves them nothing to overhang when printed
            // upside down
            translate([0, 0, g_thick - 0.01])
                linear_extrude(g2_lip_t + 0.01)
                    projection(cut=true)
                        translate([0, 0, -(g_thick - 0.05)])
                            ring_gear_teeth();
        }
        // lightening windows and bolt-pair slots, through the lip too
        translate([0, 0, -1])
            linear_extrude(g_thick + g2_lip_t + 2)
                ring_windows2d();
        // bearing seat
        translate([0, 0, -1])
            cylinder(h=g_thick + 1, d=brg_od + brg_fit, $fn=128);
        // arm bolts: a pocket for an M3 heat-set insert, opening on the bottom face (the printed top) and
        // running up to just above where the insert sits, then a clearance hole through to the lip
        for (sx = [-1, 1], sy = [-1, 1])
            translate([sx * arm_bolt_x, sy * arm_bolt_y, 0]) {
                translate([0, 0, -1])
                    cylinder(h=arm_pocket_h + 1, d=arm_insert_d, $fn=32);
                cylinder(h=g_thick + g2_lip_t + 1, d=screw_d + screw_tol, $fn=24);
            }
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
