include <../config.scad>

// Rack carriage (assembly orientation): origin on the magnet axis, z=0 is the plate underside.
// A plate rides on the rail tops with skirts outside the rails; the rack hangs under it on the +Y side
// of the pinion. The magnet sits in a pocket in the underside, over the pinion at radius 0.
module Carriage() {
    plate_hw = arm_hw + rail_w + carriage_clr + car_skirt_w;
    c0 = rack_c0 - 2;
    c1 = rack_c1 + 4;
    rack_z = car_z0 - cp_z0;
    color("seagreen")
    difference() {
        union() {
            // plate
            translate([c0, -plate_hw, 0])
                cube([c1 - c0, 2 * plate_hw, car_plate_t]);
            // skirts, front and rear
            for (sy = [-1, 1], x0 = [c1 - car_skirt_l, c0])
                translate([x0, sy > 0 ? arm_hw + rail_w + carriage_clr : -plate_hw, -car_skirt_h])
                    cube([car_skirt_l, car_skirt_w, car_skirt_h + 0.01]);
            // rack, teeth towards the pinion at -Y
            translate([(rack_c0 + rack_c1) / 2, cp_rack_y + rack_bottom, -rack_z / 2 + 0.01])
                rack(mod=c_mod, teeth=rack_teeth, thickness=rack_z, bottom=rack_bottom, backlash=c_backlash,
                     orient=FWD, anchor=BOTTOM);
        }
        // magnet pocket in the underside
        translate([0, 0, -1])
            cylinder(h=magnet_h + magnet_tol + 1, d=magnet_d + magnet_tol, $fn=48);
    }
};

// Printing orientation: plate on the bed, rack and skirts up (pocket opens upward, no overhang)
module CarriagePrint() {
    translate([0, 0, car_plate_t])
        rotate([180, 0, 0])
            Carriage();
};

CarriagePrint();
