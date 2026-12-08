include <BOSL2/std.scad>
include <BOSL2/gears.scad>

// All dimensions in mm.

base_depth = 2;

// Base plate, thickened to base_pad_t in a strip around each motor to support the risers
base_pad_t = 5;
base_pad_w = 10;
base_pad_h = base_pad_t - base_depth;   // height of the pad above the plate's top face

// Both motors hang from their milled (front) faces only; motor_clear is the gap under the driving motor
motor_clear = 10;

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
g2_lip_t  = 2.5;   // lip on the large gear, resting on the bearing's outer race face
g2_lip_id = 96;    // lip bore: must stay clear of the inner race (outer race ID is about 94-95)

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
assert(g2_lip_id < brg_od && g2_lip_id > brg_id + 10, "Ring gear lip bore must sit on the outer race only");
assert(r1 > motor_sz + 2, "Motors would collide: increase tooth counts or module");

base_margin = 40;

// Top plate on the lifted motor (0,0). A thin web with raised bosses round the M4 pan heads; its rim
// rises (filleted) to a ledge that carries the bearing's inner race, with a thin lip locating the bore.
plate_web_t    = 2;                        // web thickness round the pilot collar
plate_cb       = 2.5;                      // pan head recess, so the bolt bosses are web_t + cb tall
plate_boss_h   = plate_web_t + plate_cb;
plate_flange_t = 3;                        // ledge height above the motor face (sets the bearing plane)
plate_flange_r = 43;                       // must exceed the bearing ID/2 to bear the inner race
plate_fillet_w = 3;                        // radial width of the fillet from the web up to the ledge
plate_cyl_r    = brg_id / 2 - 0.3;         // locating lip, inside the bearing bore
plate_lip_w    = 1.5;
plate_lip_h    = 6;                        // above the ledge; 0 for no lip
plate_lip_ch   = 1;                        // 45 degree lead-in chamfer on the lip's outer top edge

// Driving motor hangs from the bracket, motor_clear above the base; the pinion top is flush with its
// shaft tip, which fixes the gear plane and so the height of the lifted motor.
m2_h = motor_clear;
g_z  = motor_len + m2_h + shaft_len - g_thick;
m1_h = g_z - motor_len - plate_flange_t;   // lift of the motor at 0,0
assert(m2_h > base_pad_h + 2, "Driving motor must clear the base pads");

// Bracket: the bottom face is flush with the driving motor's top face. Around the lifted motor it
// rises as a collar to that motor's top face (z = m1_h + motor_len).
bracket_t        = 5;      // thickness
bracket_wall     = 8;      // rim around the motors
bracket_bridge_w = 30;     // width of the strip between the two motors
bracket_sq_tol   = 0.3;    // clearance of the hole on the lifted motor body
bracket_z0       = motor_len + m2_h;
collar_h         = m1_h + motor_len - bracket_z0;
assert(collar_h > bracket_t, "Collar is lower than the bracket plate");

// NEMA 17 body has chamfered corners; the risers nest against them to resist rotation about Z
motor_chamfer = 5;         // leg length of each corner chamfer (check against your motor)
motor_hole_sp = 31;        // mounting hole square
pilot_d       = 22;        // motor pilot boss
pilot_tol     = 0.5;
screw_d       = 3;         // motor mounting screws, M3 cap head (motor thread 4.5 deep)
screw_head_d  = 5.5;
screw_head_h  = 3;
screw_recess  = 2.5;       // head sunk to the bracket's centreline
screw_tol     = 0.3;
screw_t_len   = bracket_t - screw_recess + 4;  // motor thread is only 4.5 deep

// Risers: four per motor on the base, at the chamfered corners, up to the bracket underside.
riser_d     = 11;          // radial depth (along the diagonal)
riser_w     = 12;          // width across the chamfer
riser_gap   = 0.3;         // clearance to the motor chamfer
riser_round = 1.5;
riser_u     = (motor_sz - motor_chamfer) / sqrt(2) + riser_gap;  // inner face, along the diagonal
riser_c     = riser_u + riser_d / 2;                             // bolt axis, along the diagonal
insert_d     = 5.6;        // M4 heat-set insert hole (to be confirmed)
insert_depth = 8;
// M4 bolts
m4_d      = 4;
m4_tol    = 0.4;
m4_head_d = 8;             // pan head
m4_head_h = 3.1;
m4_recess = 3;             // head recess in the bracket (driving motor bolts)
plate_boss_d = m4_head_d + 3;   // boss round each pan head in the top plate

bracket_half = max(motor_sz / 2 + bracket_wall, (riser_u + riser_d + riser_w / 2) / sqrt(2));

// Radial carriage (after the Dune Weaver "pro" arm): an arm of two rails across the ring gear carries a
// rack carriage; a small pinion on the lifted motor's shaft drives the rack. Magnet radius follows
// (pinion angle - arm angle). Carriage origin c=0 is the magnet axis, which sits on the arm's centreline.
c_mod        = 1.5;
cp_teeth     = 14;            // pinion on the lifted motor shaft
cp_thick     = 8;
c_backlash   = 0.1;           // pinion and rack
rack_bottom  = 6;             // pitch line to the back of the rack
rack_h       = 4.5;           // tooth height used for clearances (1.25 * mod + addendum, rounded)
rho_max      = 50;            // magnet travel from the centre
carriage_clr = 0.3;           // carriage-to-rail clearance
rail_w       = 6;
rail_gap     = 0.5;           // rack back to rail inner face
arm_half     = 60;            // half length of the arm; the rail ends sit over the ring gear lip
arm_foot_t   = 4;             // foot under each rail end, outside the rail, screwed to the ring gear lip
arm_foot_l   = 12;
arm_foot_w   = 10;
arm_screw_cb = 3;             // M3 head counterbore depth in the foot
arm_screw_x  = [arm_half - 9, arm_half - 3];   // two M3 per foot
car_plate_t  = 5;
car_skirt_w  = 3;
car_skirt_l  = 15;
car_skirt_h  = 5;
magnet_d     = 10;
magnet_h     = 3;
magnet_tol   = 0.3;

cp_pitch     = c_mod * PI;
cp_rack_y    = gear_dist(mod=c_mod, teeth1=cp_teeth, teeth2=0);     // pinion axis to rack pitch line
rack_teeth   = ceil((rho_max + 12) / cp_pitch);
rack_c1      = 6;                                                    // rack end towards the magnet
rack_c0      = rack_c1 - rack_teeth * cp_pitch;
arm_hw       = cp_rack_y + rack_bottom + rail_gap;                   // half channel width between rails
arm_screw_y  = arm_hw + rail_w + arm_foot_w / 2;

lip_top_z    = g_z + g_thick + g2_lip_t;
shaft_tip_z  = m1_h + motor_len + shaft_len;
cp_z0        = shaft_tip_z - cp_thick;                              // pinion top flush with the shaft tip
rail_top_z   = shaft_tip_z + 1;
car_z0       = rail_top_z + carriage_clr;                           // carriage plate underside
rail_h       = rail_top_z - lip_top_z;
assert(cp_z0 >= lip_top_z, "Pinion would foul the ring gear lip");
assert(arm_half >= rho_max + 10, "Arm too short for the carriage travel");
