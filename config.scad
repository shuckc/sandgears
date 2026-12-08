include <BOSL2/std.scad>
include <BOSL2/gears.scad>

// All dimensions in mm.

base_depth = 2;
m1_h = 14;         // lift of the motor at 0,0

// Bearing 80x100x10 (ID x OD x width), flat, on the lifted motor's axis (centered on 0,0)
brg_id = 80;
brg_od = 100;
brg_w  = 10;

// NEMA 17 body, D-shaft: 5 mm round, 4.5 mm across the flat
motor_sz   = 42.3;
motor_len  = 45;
shaft_d    = 5;
shaft_flat = 4.5;
shaft_len  = 24;
shaft_tol  = 0.1;  // clearance on the gear bore

// Herringbone gear pair (BOSL2). Centre distance r1 follows from the tooth counts.
//   Pinion (g1) on the motor at x=r1; large gear (g2) sits on the bearing's outer race at 0,0.
g_mod     = 1.5;   // module = PCD / teeth, so PCD1 = g_mod*g1_teeth, PCD2 = g_mod*g2_teeth
g1_teeth  = 20;
g2_teeth  = 90;
g_helical = 30;
g_thick   = 10;    // face width; equal to the bearing width
g_backlash = 0.15;
g2_wall   = 3;     // min. rim between the bearing OD and the large gear's tooth roots
brg_fit   = 0.1;   // clearance of the large gear bore on the bearing OD

r1 = gear_dist(mod=g_mod, teeth1=g1_teeth, teeth2=g2_teeth, helical=g_helical,
               backlash=g_backlash);
g1_pcd = g_mod * g1_teeth;
g2_pcd = g_mod * g2_teeth;
g2_root_d = g2_pcd - 2 * 1.25 * g_mod;
g2_od = g2_pcd + 2 * g_mod;
g1_od = g1_pcd + 2 * g_mod;
assert(g2_root_d >= brg_od + 2 * g2_wall,
       str("Large gear root diameter ", g2_root_d, " leaves < ", g2_wall,
           " mm around the bearing OD; need g2_teeth >= ",
           ceil((brg_od + 2 * g2_wall) / g_mod + 2.5)));
assert(r1 > motor_sz + 2, "Motors would collide: increase tooth counts or module");

g_z = 57;          // gear / bearing plane: pinion top sits 2 mm below the shaft tip (z=69)

base_margin = 40;
