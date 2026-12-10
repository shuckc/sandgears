include <../config.scad>
use <../placed.scad>

// Interference checks, run by scripts/check.sh with -D T=<n> [-D RHO=<mm>]. Each test intersects two
// parts in their assembled positions; the result must be empty.
T = 0;
RHO = rho_mesh;   // carriage position (magnet radius)

module motors() { placed_motor1(); placed_motor2(); }

if (T == 1)  intersection() { placed_base(); motors(); }
if (T == 2)  intersection() { placed_bracket(); motors(); }
if (T == 3)  intersection() { placed_top_plate(); placed_motor1(); }
// the lip is a deliberate push fit in the bearing bore (modelled 0.3 over, prints about 0.4 under): ignore
// that thin shell, flag anything else
if (T == 4)  difference() {
    intersection() { placed_bearing_seat(); placed_bearing(); }
    translate([0, 0, g_z - 0.5]) cylinder(h=brg_w + 1, r=brg_id / 2 + 0.2, $fn=128);
}
if (T == 5)  intersection() { placed_top_plate(); placed_center_pinion(); }
if (T == 6)  intersection() { placed_ring_gear(); placed_bearing(); }
if (T == 7)  intersection() { placed_ring_gear(); placed_pinion(); }
if (T == 8)  intersection() { placed_ring_gear(); placed_top_plate(); }
if (T == 9)  intersection() { placed_center_pinion(); placed_carriage(RHO); }   // pinion meshing with the rack
if (T == 10) intersection() { placed_arm(); placed_carriage(RHO); }
if (T == 11) intersection() { placed_ring_gear(); placed_carriage(RHO); }
if (T == 12) intersection() { placed_top_plate(); placed_carriage(RHO); }
if (T == 13) intersection() { placed_arm(); placed_ring_gear(); }
if (T == 14) intersection() { placed_arm(); placed_center_pinion(); }
if (T == 15) intersection() { placed_base(); placed_bracket(); }
if (T == 16) intersection() { placed_magnet(RHO); placed_carriage(RHO); }      // magnet fits its pocket
if (T == 17) intersection() { placed_pinion(); placed_bracket(); }
if (T == 18) intersection() { placed_pinion(); motors(); }
if (T == 19) intersection() { placed_bearing(); motors(); }
if (T == 20) intersection() { placed_ring_gear(); motors(); }
if (T == 21) intersection() { placed_bracket(); placed_top_plate(); }
if (T == 22) intersection() { placed_base(); placed_ring_gear(); }
if (T == 23) intersection() { placed_top_plate(); placed_bearing(); }
if (T == 24) intersection() { placed_ring_gear(); placed_bearing_seat(); }
if (T == 25) intersection() { placed_bracket(); placed_bearing_seat(); }
if (T == 26) intersection() { placed_top_plate(); placed_bearing_seat(); }
if (T == 27) intersection() { placed_bearing_seat(); motors(); }
if (T == 28) intersection() { placed_bearing_seat(); placed_carriage(RHO); }
// homing switch and cone: with the arm turned right round (the ramp sweeps the lever), the cone clear of the pinion and rails
module homing() { placed_switch(RHO); placed_cone(RHO); }
if (T == 29) intersection() { placed_switch(RHO); rotate(-90) placed_carriage(RHO); }
if (T == 30) intersection() { placed_switch(RHO); rotate(90) placed_carriage(RHO); }
if (T == 31) intersection() { homing(); placed_center_pinion(); }
if (T == 32) intersection() { homing(); placed_arm(); }
if (T == 33) intersection() { homing(); placed_top_plate(); }
if (T == 36) intersection() { placed_magnet(RHO); placed_center_pinion(); }
if (T == 35) intersection() { homing(); placed_motor1(); }
if (T == 34) intersection() { homing(); placed_bearing_seat(); }
