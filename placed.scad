include <config.scad>
use <parts/motor.scad>
use <parts/bearing.scad>
use <parts/pinion.scad>
use <parts/ring_gear.scad>
use <parts/base.scad>
use <parts/bracket.scad>
use <parts/top_plate.scad>
use <parts/bearing_seat.scad>
use <parts/center_pinion.scad>
use <parts/arm.scad>
use <parts/carriage.scad>
use <parts/magnet.scad>

// Every part in its assembled (world) position, shared by assembly.scad and the interference checks.
module placed_base() { Base(); }
module placed_motor1() { translate([0, 0, m1_h]) Motor(); }
module placed_motor2() { translate([r1, 0, m2_h]) Motor(); }
module placed_top_plate() { translate([0, 0, m1_h + motor_len]) TopPlate(); }
module placed_bearing_seat() { translate([0, 0, m1_h + motor_len - seat_t]) BearingSeat(); }
module placed_bearing() { translate([0, 0, g_z]) Bearing(); }
module placed_ring_gear() { translate([0, 0, g_z]) RingGear(); }
module placed_pinion() { translate([r1, 0, g_z]) Pinion(); }
module placed_bracket() { translate([0, 0, bracket_z0]) Bracket(); }
module placed_center_pinion() { translate([0, 0, cp_z0]) CenterPinion(); }
module placed_arm() { translate([0, 0, lip_top_z]) Arm(); }
// rho: magnet radius from the centre
module placed_carriage(rho) { translate([rho, 0, car_z0]) Carriage(); }
module placed_magnet(rho) { translate([rho, 0, car_z0]) Magnet(); }
