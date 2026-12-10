include <../config.scad>
use <profiles.scad>

// Rack carriage (assembly orientation): origin on the magnet axis, z=0 is the underside of the legs.
// An "H" from above: a leg over each rail, with a V-way skirt hooking under the rail's diamond edge so
// it cannot lift off, joined by a crossbar near the front that holds the pressed-in magnet (centred over
// the pinion at radius 0) and a rear tie closing the far end. The rack hangs under the +Y leg beside
// the pinion, with the homing ramp below its back.
module Carriage() {
    plate_hw = arm_hw + rail_w + rail_ridge + carriage_clr + car_skirt_w;
    c0 = rack_c0 - 2;
    c1 = rack_c1;                                  // front end of the legs, where the rack ends
    rack_z = car_z0 - cp_z0;
    zr0 = -carriage_clr - rail_h;      // rail underside in carriage coordinates

    // skirt cross-section on the +Y side: a block hugging the rail, less the clearance-offset rail
    module skirt2d() {
        difference() {
            translate([arm_hw + rail_w - 1, zr0 + car_hook_z])
                square([rail_ridge + car_skirt_w + carriage_clr + 1, -(zr0 + car_hook_z)]);
            offset(delta=carriage_clr)
                translate([arm_hw, zr0])
                    RailProfile();
        }
    }
    module skirt(x0, len) {
        for (m = [0, 1])
            mirror([0, m, 0])
                translate([x0, 0, 0])
                    rotate([90, 0, 90])
                        linear_extrude(len)
                            skirt2d();
    }

    color("seagreen")
    difference() {
        union() {
            // "H" from above: two legs along the rails and cross ties between them. The +Y leg reaches
            // in over the rack's back so the rack hangs from it; the -Y leg just covers its rail.
            translate([c0, cp_rack_y, 0])
                cube([c1 - c0, plate_hw - cp_rack_y, car_plate_t]);
            translate([c0, -plate_hw, 0])
                cube([c1 - c0, plate_hw - arm_hw, car_plate_t]);
            // the H's crossbar, holding the magnet pocket
            translate([-car_front, -plate_hw, 0])
                cube([2 * car_front, 2 * plate_hw, car_plate_t]);
            // rear tie, closing the open end of the H
            translate([c0, -plate_hw, 0])
                cube([car_tie_w, 2 * plate_hw, car_plate_t]);
            // V-ways: the skirts hook under the rails' diamond edges along the whole length of each leg
            skirt(c0, c1 - c0);
            // rack, teeth towards the pinion at -Y
            translate([(rack_c0 + rack_c1) / 2, cp_rack_y + rack_bottom, -rack_z / 2 + 0.01])
                rack(mod=c_mod, teeth=rack_teeth, thickness=rack_z, bottom=rack_bottom, backlash=c_backlash,
                     orient=FWD, anchor=BOTTOM);
            // homing ramp: a solid bar under the rack, tooth tips to back (tooth gaps filled), hanging towards the disk
            // below the pinion's bottom face: shallow at ramp_x0, ramp_z deep after ramp_len, then that deep to the front
            // end. Under the pinion (up to the tooth roots) its top stops at the pinion's bottom face; behind the roots it
            // joins the rack's back.
            for (seg = [[ramp_y0, ramp_y_root, 0], [ramp_y_root, ramp_y1, 0.01]])
                translate([0, seg[1], 0])
                    rotate([90, 0, 0])
                        linear_extrude(seg[1] - seg[0])
                            polygon([[ramp_x0, -rack_z + seg[2]], [ramp_x0 + ramp_len, -rack_z - ramp_z],
                                     [c1, -rack_z - ramp_z], [c1, -rack_z + seg[2]]]);
        }
        // magnet pocket in the underside of the front end, the magnet a press fit from that face
        translate([0, 0, -1])
            cylinder(h=magnet_pocket + 1, d=magnet_d + magnet_tol, $fn=64);
        translate([0, 0, -0.01])
            cylinder(h=magnet_ch + 0.01, d1=magnet_d + magnet_tol + 2 * magnet_ch, d2=magnet_d + magnet_tol, $fn=64);
    }
};

// Printing orientation: tops of the legs and ties on the bed, rack and skirts up (the magnet pocket opens upwards,
// under a floor on the bed)
module CarriagePrint() {
    translate([0, 0, car_plate_t])
        rotate([180, 0, 0])
            Carriage();
};

CarriagePrint();
