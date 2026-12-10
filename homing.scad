include <config.scad>
use <parts/motor.scad>
use <parts/center_pinion.scad>
use <parts/microswitch.scad>
use <parts/cone.scad>
use <parts/top_plate.scad>
use <parts/bearing_seat.scad>
use <parts/carriage.scad>

// Homing switch study: a floating copy of the lifted stepper (z=0 at its back face) with the centre pinion,
// the micro switch on the +X side of the top face, the cone between them, and the carriage whose ramp pushes
// the cone down onto the switch lever as the magnet nears the spindle. The switch lever points at the shaft
// (pivot outboard) and its tip carries the cone's flat underside. The body is held by the top plate's wall,
// the bearing seat round the plate.
rho = 20;     // magnet radius from the spindle (the carriage's position along the arm); the cone follows the ramp

motor_top = motor_len;
tip_z     = motor_len + shaft_len;
pin_z0    = tip_z - cp_thick;
pivot_x   = sw_cx + sw_l / 2 - sw_pivot_in;       // lever pivot, world x (switch turned 180 deg about z)

cone_r_b  = cone_d_bot / 2;

// travel needed to operate and to reset, and the radii where the ramp does that, found going inwards from far out
down_trip  = sw_free_h - sw_op_h;
down_reset = sw_free_h - sw_rel_h;
function find(f, from, step=0.05) = let (a = [for (r = [from : -step : -15]) if (f(r)) r]) len(a) ? a[0] : undef;
rho_trip  = find(function (r) cone_down(r) >= down_trip, 30);
rho_reset = find(function (r) cone_down(r) >= down_reset, 30);
d_now     = cone_down(rho);

tip_x = pivot_x - sw_lever_len * cos(sw_lever_ang(sw_free_h));
echo(str("cone: d ", cone_d_bot, " to ", cone_d_top, ", free gap under pinion ", cone_gap, "; switch trips at rho=", rho_trip,
         " and resets from rho=", rho_reset, "; deepest push ", cone_down(-15), " (lever floor at ", sw_free_h - sw_h - sw_lever_t, ")"));
echo(str("rho=", rho, ": cone down ", d_now, ", lever tip height ", sw_free_h - d_now));
assert(abs(rho_trip) < 0.1, "The switch must trip with the magnet over the spindle: adjust ramp_x0");
assert(cone_down(-15) < sw_free_h - sw_h - sw_lever_t - 0.3, "The ramp would crush the lever onto the switch body");
assert(sw_z0 + sw_free_h - cone_down(-15) - cone_sleeve_h >= motor_top + motor_lip_h + 0.3, "The cone's sleeve would reach the motor's locating lip");
assert(cone_gap > 0.3, "Cone would reach the pinion");
assert(norm([tip_x, sw_lever_w / 2]) < cone_r_b, "Lever tip must lie under the cone");

Motor();
translate([0, 0, motor_top])
    TopPlate();
translate([0, 0, motor_top - seat_t])
    BearingSeat();
translate([0, 0, pin_z0])
    CenterPinion();
translate([sw_cx, 0, sw_z0])
    rotate(180)
        Microswitch(h=sw_free_h - d_now);
translate([0, 0, sw_z0 + sw_free_h - d_now])
    Cone();
// carriage (the rails and arm are left out), its underside 1 mm + clearance above the shaft tip
translate([rho, 0, tip_z + 1 + carriage_clr])
    Carriage();
