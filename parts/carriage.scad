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
    // x of the rear tie and the repeats of it along the open length: the whole length (rear tie to the crossbar) split
    // into as many equal bays as come nearest car_tie_pitch
    bays = max(1, round((-car_front - c0) / car_tie_pitch));
    tie_x = [for (k = [0 : bays - 1]) c0 + k * (-car_front - c0) / bays];
    zr0 = -carriage_clr - rail_h;      // rail underside in carriage coordinates

    // rounded rectangle, corners radius car_win_r
    module win2d(x0, x1, y0, y1) {
        offset(r=car_win_r) offset(delta=-car_win_r)
            translate([x0, y0])
                square([x1 - x0, y1 - y0]);
    }
    // The plate outline: the whole rectangle less, between the ties, the open channel bays (between the legs) and a
    // lightening window through each leg, the two rows the same width: both run out to the rail's outer face (where the
    // skirt starts) and in to y_bar, the rack's back face (the plate stays under the rack itself), mirrored about the
    // axis. The channel's -Y edge is car_rim_in short of the -Y window. The channel is open beyond the crossbar, out to
    // the front end. Over the magnet, between the crossbar's edges, there are windows in the two outer rows only.
    module plate2d() {
        win_y = arm_hw + rail_w + carriage_clr;
        y_bar = cp_rack_y + rack_bottom;
        ch_y0 = -(y_bar - car_rim_in);
        difference() {
            translate([c0, -plate_hw])
                square([c1 - c0, 2 * plate_hw]);
            for (i = [0 : len(tie_x) - 1]) {
                x0 = tie_x[i] + car_tie_w;
                x1 = i + 1 < len(tie_x) ? tie_x[i + 1] : -car_front;
                win2d(x0, x1, ch_y0, cp_rack_y);
                win2d(x0, x1, y_bar, win_y);
                win2d(x0, x1, -win_y, -y_bar);
            }
            win2d(car_front, c1 + 2 * car_win_r, ch_y0, cp_rack_y);
            win2d(-car_front + car_tie_w, car_front - car_tie_w, y_bar, win_y);
            win2d(-car_front + car_tie_w, car_front - car_tie_w, -win_y, -y_bar);
            // the channel's window over the magnet, round the ring that holds it (the ring merges with the legs' bars; the
            // thin slivers left between the ring and the rack-side bar are dropped by the opening)
            offset(r=car_win_r) offset(delta=-car_win_r)
                difference() {
                    translate([-car_front + car_tie_w, ch_y0])
                        square([2 * (car_front - car_tie_w), cp_rack_y - ch_y0]);
                    circle(r=car_front, $fn=64);
                }
        }
    }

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
            // the plate: "H" from above, two legs along the rails joined by the crossbar (holding the magnet pocket) and by
            // the tie bars, the open channel bays between them and the lightening windows all with rounded corners. The +Y
            // leg reaches in over the rack's back so the rack hangs from it; the -Y leg just covers its rail.
            linear_extrude(car_plate_t)
                plate2d();
            // the ring round the magnet hangs below the plate to make room for the magnet and the plate over it; its outer
            // face is a 45 degree chamfer over the whole proud height, so if the carriage deflects onto the pinion's teeth it
            // rides up and over them
            if (car_boss_h > 0)
                translate([0, 0, -car_boss_h])
                    cylinder(h=car_boss_h + 0.01, r1=car_front - car_boss_h, r2=car_front, $fn=96);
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
        // 45 degree chamfer along the two long outer edges of the top face (the face that prints on the bed)
        for (m = [0, 1])
            mirror([0, m, 0])
                translate([c0 - 1, 0, 0])
                    rotate([90, 0, 90])
                        linear_extrude(c1 - c0 + 2)
                            polygon([[plate_hw + 0.01, car_plate_t + 0.01],
                                     [plate_hw - car_chamfer - 0.01, car_plate_t + 0.01],
                                     [plate_hw + 0.01, car_plate_t - car_chamfer - 0.01]]);
        // magnet pocket in the underside of the front end, the magnet a press fit from that face
        translate([0, 0, -car_boss_h - 1])
            cylinder(h=magnet_pocket + 1, d=magnet_d + magnet_tol, $fn=64);
        translate([0, 0, -car_boss_h - 0.01])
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
