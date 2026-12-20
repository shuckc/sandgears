include <BOSL2/std.scad>
include <BOSL2/gears.scad>

// All dimensions in mm.

base_depth = 2;

// Base plate, thickened to base_pad_t in a strip around each motor to support the risers
base_pad_t = 5;
base_pad_h = base_pad_t - base_depth;   // height of the pad above the plate's top face

// Both motors hang from their milled (front) faces only; motor_clear is the gap under the driving motor
motor_clear = 6;

// Bearing 80x100x10 (ID x OD x width), flat, on the lifted motor's axis (centered on 0,0)
brg_id = 80;
brg_od = 100;
brg_w  = 10;

// NEMA 17 body, D-shaft: 5 mm round, 4.5 mm across the flat
motor_sz   = 42.3;
motor_len  = 45;
motor_lip_d  = 22;       // locating lip on the front face
motor_lip_h  = 2;
motor_plug_w   = 16.5;   // cable plug on the back (z=0) end: width, height up the body
motor_plug_h   = 10;
motor_plug_out = 10;     // clear space beyond the side face for the cable to leave
motor_plug_ang = -90;    // side the plug faces (deg from +X; -90 = -Y, away from the bridge)
// WK1-X micro switch (mktechnic.com), 'bend toward left' legs, straight 13.5 mm lever. Body axes: X along the
// length, Y through the mounting holes, z=0 the legs' face. Lever heights are measured, not on the drawing.
sw_l         = 12.8;   // body length
sw_w         = 5.8;    // body thickness (along the mounting holes)
sw_h         = 5.8;    // body height, legs' face to lever pivot face
sw_hole_d    = 2;      // two mounting holes
sw_hole_sp   = 6.5;    // between hole centres
sw_hole_z    = 2;      // hole centre above the legs' face
sw_leg_sp    = 5.15;   // legs at -sp, 0, +sp
sw_leg_w     = 0.8;
sw_leg_t     = 0.6;
sw_leg_drop  = 3.5;    // legs below the body before they bend
sw_leg_out   = 4;      // bent length beyond the body face, toward -Y
sw_pivot_in  = 0.8;    // lever pivot inset from the body's end
sw_lever_len = 13.5;   // from the pivot at the body's left end
sw_lever_w   = 4;
sw_lever_t   = 0.3;
sw_lever_x   = 4.3;    // button position from the left end of the body
sw_free_h     = 10;    // lever tip top above the body's bottom: free,
sw_op_h       = 8.55;  // at the operating point (switch trips going down),
sw_rel_h      = 9;     // and where it resets going up. Measured, a few grammes of load
function sw_lever_ang(h) = asin((h - sw_h - sw_lever_t) / sw_lever_len);   // lever angle for its tip height h

// Homing disk (the cone_* parameters): floats on the lifted motor's shaft between the switch lever and the centre
// pinion. Its flat underside rests on the lever tip, which springs it up; the carriage's ramp pushes it down onto the
// lever.
cone_bore      = 5.35;  // on the 5 mm shaft (5.5 and 5.4 printed loose, 5.3 a push fit)
cone_h         = 3;
cone_sleeve_h  = 9;     // sleeve down the shaft from the cone's underside, printed with it, to guide the sliding
cone_sleeve_wall = 1.5;
sw_lip_gap     = 0.5;   // switch body's face nearest the shaft, clear of the 22 mm locating lip
sw_contact_gap = 1;     // legs' underside above the motor's top face
sw_z0          = motor_len + sw_contact_gap + sw_leg_drop;    // switch legs' face (world z, motor back face at 0)
// M2 x 3 x 3.2 heat-set inserts (3 long, 3.2 OD) in the switch fixture's wall, pushed in from the rear
m2_insert_d      = 3.1;   // pocket hole, as the M3's 4.1 for a 4.2 OD
m2_insert_len    = 3;
m2_insert_relief = 1;     // pocket beyond the insert for displaced plastic
m2_clear_d       = 2.4;   // bolt clearance through the wall's floor
sw_floor         = 1;     // wall between the pocket and the switch
sw_wall_t        = sw_floor + m2_insert_len + m2_insert_relief;
sw_wall_ch       = 1;     // chamfer on the wall's top rear edge (cosmetic)
sw_ledge         = 1;     // shelf from the wall under the switch body, its underside carrying the lever's load down through the plate
assert(sw_floor >= 1, "Switch wall floor under 1 mm");
shaft_d    = 5;
shaft_flat = 4.5;
shaft_len  = 24;
shaft_tol  = 0.2;  // clearance on the gear bore (0.1 printed 4.9 against a 4.99 shaft)

// Herringbone gear pair (BOSL2). Centre distance r1 follows from the tooth counts.
//   Pinion (g1) on the motor at x=r1; large gear (g2) sits on the bearing's outer race at 0,0.
g_mod     = 1.5;   // module = PCD / teeth, so PCD1 = g_mod*g1_teeth, PCD2 = g_mod*g2_teeth
g1_teeth  = 20;
g2_teeth  = 90;
g_helical = 30;
g_thick   = 10;    // face width; equal to the bearing width
g_backlash = 0.15;
g2_wall   = 3;     // min. rim between the bearing OD and the large gear's tooth roots
brg_fit   = 0.35;  // large gear bore over the bearing OD (measured 100.00), modelled oversize because the print shrinks about 0.4% (80.3 -> 80.00, 77.3 -> 76.92), so 100.35 should print at about 100.0. First print: untested
brg_seat_ch = 1;     // 45 degree lead-in chamfer on the seat's open edge, to start the bearing in
// Lightening windows in the ring gear: hub wall round the bearing seat, rim under the teeth, and a solid
// sector either side (round the arm bolts and the pinion mesh); the windows between are split by a spoke.
ring_hub_w     = 2;
ring_rim_w     = 2;
ring_solid_deg = 23.4; // angle from the X axis to the first top/bottom window; the arm bolts sit at about 18.9, so the spoke between this and the slot edge is centred on them
ring_spoke_deg = 4.39;  // angular width of each spoke: 4 mm as a chord at the hub ring (the fillets widen it a little)
ring_window_r  = 3;    // corner radius of the windows
ring_web_drop  = 5;    // the web between the hub and the rim is this much thinner than the gear, recessed from the bearing face
ring_boss_wall = 2;    // plastic round each insert pocket, in the full-height boss that keeps the pocket its depth
ring_slot_deg  = 29;   // angular span of the window between each pair of arm bolts, centred on the X axis (leaves the bolt spoke about 10 mm wide at the bolts)
g2_lip_t  = 2.5;   // lip on the large gear, resting on the bearing's outer race face
g2_lip_id = 97.08; // lip bore: must stay clear of the inner race and its seal; the outer race is 1.70 thick, so the lip lands on its OD side only (96 touched the seal)

r1 = gear_dist(mod=g_mod, teeth1=g1_teeth, teeth2=g2_teeth, helical=g_helical,
               backlash=g_backlash);
// BOSL2 sizes helical gears by their normal module, so the true (transverse) diameters are larger
// than mod * teeth; always take them from the library.
g1_pcd = 2 * pitch_radius(mod=g_mod, teeth=g1_teeth, helical=g_helical);
g2_pcd = 2 * pitch_radius(mod=g_mod, teeth=g2_teeth, helical=g_helical);
g2_root_d = 2 * root_radius(mod=g_mod, teeth=g2_teeth, helical=g_helical);
g2_od = 2 * outer_radius(mod=g_mod, teeth=g2_teeth, helical=g_helical);
g1_od = 2 * outer_radius(mod=g_mod, teeth=g1_teeth, helical=g_helical);
assert(g2_root_d >= brg_od + 2 * g2_wall,
       str("Large gear root diameter ", g2_root_d, " leaves < ", g2_wall,
           " mm around the bearing OD; need g2_teeth >= ",
           ceil((brg_od + 2 * g2_wall + 2.5 * g_mod) * cos(g_helical) / g_mod)));
assert(g2_lip_id < brg_od && g2_lip_id > brg_id + 10, "Ring gear lip bore must sit on the outer race only");
assert(r1 > motor_sz + 2, "Motors would collide: increase tooth counts or module");

base_margin = 40;
// Slots in the base plate for M3 screws into an enclosure, on the diagonals so the plate can shift both ways
base_slot_d     = 3.4;   // M3 clearance
base_slot_adj   = 5;     // adjustment along each slot
base_slot_inset = 8;     // slot centre from the plate edges

// Top plate on the lifted motor (0,0): a thin web in the bracket's rim outline (lugs at the riser bolts), with raised
// bosses round the M3 cap heads. It sits on the motor's top face, inside the bearing seat's pocket.
plate_web_t    = 2;                        // web thickness round the pilot collar
// Bearing seat: a ring between the bracket and the top plate, round the motor and bolted down by the riser
// bolts. Its outer annulus rises seat_ledge_t above the motor's top face to carry the bearing's inner race (setting
// the bearing plane), with a thin lip locating the bore.
seat_t         = 2;                        // thickness below the motor's top face (the bracket's collar is this much lower)
seat_ledge_t   = 2;                        // ledge height above the motor's top face
seat_r         = 42.5;                     // must exceed the bearing ID/2 to bear the inner race
seat_lip_r     = brg_id / 2 + 0.15;        // locating lip, a push fit in the bearing bore (80.3 modelled, prints about 0.4 under)
seat_lip_w     = 1.5;
seat_lip_h     = brg_w;                    // above the ledge, up to the bearing's top face; 0 for no lip
seat_lip_ch    = 1;                        // 45 degree lead-in chamfer on the lip's outer top edge
seat_pocket_r  = seat_lip_r - seat_lip_w;  // the plate sits in here
seat_win_r     = 2;                        // corner radius of the lightening windows through the seat's disc (their inner faces are the top plate's outline)
plate_clip_clr = 1.5;                      // clearance from the plate's trimmed outline to the seat's lip
plate_clip_r   = seat_pocket_r - plate_clip_clr;   // the plate's outline is trimmed to this circle, which the +X web follows between the motor screw bosses
plate_hole_bar = 3;                        // plate kept round the switch wires' hole: at its far end (the trimmed arc) and either side
plate_ring_od  = 26;                       // the plate keeps a ring this wide round the motor's locating lip (the wire hole starts outside it)
assert((plate_ring_od - pilot_d - pilot_tol) / 2 >= 0.7, "Ring round the plate's pilot hole under 0.7 mm");
sw_leg_gap     = 0.3;    // switch's nearest leg to the plate's ring
sw_cx          = max(motor_lip_d / 2 + sw_lip_gap + sw_l / 2,
                     plate_ring_od / 2 + sw_leg_gap + sw_leg_sp + sw_leg_w / 2);   // switch centre, on the +X side: body clear of the motor's lip, legs clear of the ring

// Driving motor hangs from the bracket, motor_clear above the base; the pinion top is flush with its
// shaft tip (less pinion_drop), which fixes the gear plane and so the height of the lifted motor.
m2_h = motor_clear;
pinion_drop = 1;   // the pinion sits this far below the shaft tip, which lowers the gear plane and the bearing
g_z  = motor_len + m2_h + shaft_len - g_thick - pinion_drop;
m1_h = g_z - motor_len - seat_ledge_t;   // lift of the motor at 0,0
assert(seat_lip_h <= brg_w, "Bearing seat lip must not stand above the bearing's top face");
assert(m2_h > base_pad_h + 2, "Driving motor must clear the base pads");

// Bracket: the bottom face is flush with the driving motor's top face. Around the lifted motor it
// rises as a collar to the underside of the bearing seat (z = m1_h + motor_len - seat_t).
bracket_t        = 5;      // thickness
bracket_wall     = 7;      // rim around the motors
bracket_bridge_w = 30;     // width of the strip between the two motors
bridge_bar       = 5;      // solid bar left each side of the hollowed bridge
bridge_end_bar   = 0;      // and at its ends, between the window and each motor's rim (0: the window runs right up to the motors' rims)
bridge_corner_r  = 5;      // corner radius of the bridge cutout
bridge_t         = 3;      // thickness of the bridge strip between the motors (the collar and plate stay bracket_t)
bridge_rise      = 1;      // the same outline is raised this far above the base plate, under the bridge
bracket_sq_tol   = 0.3;    // clearance of the hole on the lifted motor body
bracket_z0       = motor_len + m2_h;
collar_h         = m1_h + motor_len - seat_t - bracket_z0;   // up to the bearing seat
assert(collar_h > bracket_t, "Collar is lower than the bracket plate");

// NEMA 17 body has chamfered corners; the risers nest against them to resist rotation about Z
motor_diag    = 54;        // across opposite chamfer faces; measured up to 53.93, flats slightly under 42 (datasheet: 42.3 max)
motor_chamfer = motor_sz - motor_diag / sqrt(2);   // leg length of each corner chamfer (4.12)
motor_hole_sp = 31;        // mounting hole square
pilot_d       = 22;        // motor pilot boss
pilot_tol     = 0.5;
screw_d       = 2.9;       // motor mounting screws, M3 cap head, as measured
screw_head_d  = 5.28;
screw_head_h  = 3.15;
screw_floor   = 3.8;       // bracket thickness clamped under the screw head
screw_recess  = bracket_t - screw_floor;   // counterbore depth, so the plate stays bracket_t overall
screw_tol     = 0.3;
screw_t_len   = 11 - screw_head_h;   // shank under the head: the screws are 11 mm overall
motor_thread  = screw_t_len - 3.1;   // usable thread depth: driven home, 3.1 mm of the screw's thread is left visible
// Top plate bosses for the lifted motor's own screws: the same 3.8 mm clamped under the head and the
// same head recess as the bracket has over the driving motor.
plate_m3_boss_h = screw_floor + screw_recess;
plate_m3_boss_d = screw_head_d + screw_tol + 3;
sw_slot_y1 = motor_hole_sp / 2 - plate_m3_boss_d / 2 - 1;   // switch wire slot in the plate and seat: up to the motor screw boss

// Risers: four per motor on the base, at the chamfered corners, up to the bracket underside.
riser_d     = 11;          // radial depth (along the diagonal)
riser_w     = 13;          // width across the chamfer
riser_gap   = 0.3;         // clearance to the motor chamfer
riser_round = 1.5;
riser_u     = (motor_sz - motor_chamfer) / sqrt(2) + riser_gap;  // inner face, along the diagonal: from the motor only
// The bolt axis is fixed: base, bracket and top plate must stay hole-compatible whatever the motor
// dimensions do. It is constrained (insert wall, below), never derived.
riser_c     = 32.80;       // bolt axis, distance from the motor axis along the diagonal
riser_wall  = 1;           // minimum plastic between an insert pocket and the riser's inner / outer edge
// Riser bolts: eight M3 cap-head bolts into M3x6x4.2 heat-set inserts pushed in from the riser tops, so the
// bracket comes off easily; with eight of them there is plenty of clamp.
insert_d      = 4.1;      // pocket hole for a 4.2 mm OD insert (tested: 4.1 melts in cleanly)
insert_len    = 6;
insert_relief = 1;        // pocket below the insert for displaced plastic and the bolt tip
insert_depth  = insert_len + insert_relief;
assert(riser_c - insert_d / 2 - riser_u >= riser_wall,
       str("Insert pocket leaves only ", riser_c - insert_d / 2 - riser_u, " mm to the riser's inner face; need ", riser_wall));
assert(riser_u + riser_d - riser_c - insert_d / 2 >= riser_wall,
       str("Insert pocket leaves only ", riser_u + riser_d - riser_c - insert_d / 2, " mm to the riser's outer face; need ", riser_wall));
riser1_L      = 19 - screw_head_h;   // lifted motor: M3 x 19 overall
riser2_L      = 11 - screw_head_h;   // driving motor: M3 x 11 overall
riser_cb      = screw_head_h + 0.25; // head recess in the bracket over the driving motor
riser_floor   = 1.0;                 // plate left under each head in the lifted motor's top plate; with the 19 mm
                                     // bolt this puts the tip about 4 mm into the insert
plate_cb      = screw_head_h + 0.35; // head counterbore in the top plate
plate_boss_h  = riser_floor + plate_cb;
plate_boss_d  = screw_head_d + 3;    // boss round each head in the top plate
riser_head1_z = m1_h + motor_len + riser_floor;          // head underside, lifted motor
riser_head2_z = bracket_z0 + bracket_t - riser_cb;       // head underside, driving motor
riser_eng1    = bracket_z0 - (riser_head1_z - riser1_L); // bolt depth below the riser top
riser_eng2    = bracket_z0 - (riser_head2_z - riser2_L);
assert(riser_eng1 >= 3.5 && riser_eng1 <= insert_depth && riser_eng2 >= 3.5 && riser_eng2 <= insert_depth,
       str("Riser bolts reach ", riser_eng1, " and ", riser_eng2, " mm into their inserts; need 3.5 to ", insert_depth));

// The riser lugs must be a strict enlargement of the rim bars: each lug's side edge has to meet the bar's
// outer edge before the bar's own corner chamfer starts, otherwise the outline pinches at the join.
assert(riser_w / 2 >= (motor_chamfer + bracket_wall * (2 - sqrt(2))) / sqrt(2),
       "riser_w too narrow: the bracket outline would pinch where the lugs meet the rim bars");

bracket_half = max(motor_sz / 2 + bracket_wall, (riser_u + riser_d + riser_w / 2) / sqrt(2));

// Radial carriage (after the Dune Weaver "pro" arm): an arm of two rails across the ring gear carries a
// rack carriage; a small pinion on the lifted motor's shaft drives the rack. Magnet radius follows
// (pinion angle - arm angle). Carriage origin c=0 is the magnet axis, which sits on the arm's centreline.
c_mod        = 1.5;
cp_teeth     = 14;            // pinion on the lifted motor shaft
cp_thick     = 6;
c_backlash   = 0.1;           // pinion and rack
cp_od         = 2 * outer_radius(mod=c_mod, teeth=cp_teeth);   // pinion tip diameter
cone_extra     = 3;         // the homing disk reaches this far past the pinion's tooth tips, so it stays under the ramp's solid back and well over the lever
cone_d         = cp_od + 2 * cone_extra;   // homing disk diameter
cone_ch        = 1.5;       // 45 degree chamfer on the disk's top outer edge, so the ramp rides up it and does not jam on the edge
rack_bottom  = 6;             // pitch line to the back of the rack
rack_h       = 4.5;           // tooth height used for clearances (1.25 * mod + addendum, rounded)
bed          = 256;           // Bambu Lab A1 bed, the arm must print straight on it
arm_len      = 250;           // arm (rail) length; the carriage tail sweeps out the far side of the centre,
                              // so the arm must span about 2 x reach + 24 mm
arm_half     = arm_len / 2;
rho_max      = arm_half - 16; // magnet reach from the centre (axis of the magnet)
carriage_clr = 0.3;           // carriage-to-rail clearance
rail_w       = 8;             // solid part of each rail, inner face to the diamond ridge
rail_ridge   = 4.5;           // ridge protrusion: the rail's outer edge is a 45 degree point ("<__>")
rail_gap     = 0.5;           // rack back to rail inner face
arm_bolt_x   = 62;            // one M3 per rail end (4 total), in a counterbore from the rail top
arm_cb       = screw_head_h + 0.35;
arm_bolt_L   = 19 - screw_head_h;   // M3 cap-head bolts, 19 mm overall
// Rail bolts thread into M3x6x4.2 heat-set inserts in the ring gear. The insert is pushed in from the gear's
// underside (its printed top) and the bolt enters from the opposite face, so the clamp load pulls the insert
// up against the pocket ceiling, through the material, never back out of the hole. The gear is thick, so the
// insert sits wherever puts the bolt tip near its bottom end (arm_insert_z, from the gear's underside).
arm_insert_d      = 4.1;      // pocket hole for a 4.2 mm OD insert (tested)
arm_insert_len    = 6;
arm_insert_relief = 1;        // pocket above the insert, for displaced plastic and the insert's seating
car_plate_t  = 3;             // plate thickness (the magnet's ring below is thicker: car_boss_h)
car_skirt_w  = 3;
car_tie_w    = 3;             // rear tie closing the far end of the carriage, along the rails (and each repeat of it)
// The same tie bar is repeated along the open length of the carriage, with a lightening window through each leg's plate
// between ties. A window stops at the footprint of the V-way skirt (its inner edge is the rail's outer face, plus the
// clearance) and at the rack's back face, so the skirts and the rack are solid plate down to the print bed. The two
// rows are the same width (mirrored), and the -Y leg's inner bar, car_rim_in wide, separates its row from the channel.
// There are also windows in the two outer rows over the magnet, between the crossbar's edges.
car_tie_pitch = 30;           // ties repeat at about this pitch, in equal bays from the rear tie to the crossbar
car_rim_in   = 2;             // bar between the -Y leg's window and the channel
car_win_r    = 2;             // window corner radius
car_chamfer  = 5;             // 45 degree chamfer along the two long outer edges of the face that prints on the bed
car_lead     = 6;             // legs continue this far in front of the magnet crossbar
car_hook_z   = 2;             // skirt bottom above the arm underside, so the skirt hooks under the ridge
magnet_d     = 15;            // pressed into a pocket in the carriage's underside (the rack's face), flush with it
magnet_h     = 3;
magnet_tol   = 0.1;           // press fit: pocket this much over the magnet's diameter (small holes print under)
magnet_ch    = 0.5;           // lead-in chamfer on the pocket's mouth
magnet_pocket = magnet_h;     // pocket depth: the magnet's face is flush with the ring's underside
magnet_floor = 1;             // plate over the magnet (retains it against the ball's pull)
ball_d       = 20;            // steel ball rolling in the sand above the magnet (shown in the assembly only)
ball_gap     = 5;             // ball's underside above the carriage's top face: the table floor and its clearance (not modelled)
car_ring_w   = 3;             // ring of plate round the magnet
car_boss_h   = max(0, magnet_h + magnet_floor - car_plate_t);   // the ring hangs this far below the plate to make room for the magnet
assert(car_plate_t + car_boss_h - magnet_pocket >= 0.8, "Carriage floor over the magnet under 0.8 mm");
car_front    = magnet_d / 2 + magnet_tol / 2 + car_ring_w;   // front end of the carriage, from the magnet axis; also the ring's outer radius

cp_pitch     = c_mod * PI;
cp_rack_y    = gear_dist(mod=c_mod, teeth1=cp_teeth, teeth2=0);     // pinion axis to rack pitch line
rack_c1      = car_front + car_lead;                                 // rack runs to the carriage's front end, so the pinion stays
                                                                     // engaged if the motor over-runs past the centre
rack_teeth   = ceil((rho_max + 6 + rack_c1) / cp_pitch);             // tail end as before: rack_c0 = -(rho_max + 6) at the nearest tooth
rack_c0      = rack_c1 - rack_teeth * cp_pitch;
arm_hw       = cp_rack_y + rack_bottom + rail_gap;                   // half channel width between rails
assert(cone_d / 2 <= arm_hw - 1, "Homing disk would foul the arm's rails");
// Homing ramp: a solid wedge bar under the rack (from the tooth tips back to the rack's back, the tooth gaps filled),
// hanging below the pinion's bottom face towards the disk. Its shallow end is ramp_x0 (carriage x); it deepens by
// ramp_z over ramp_len then stays that deep to the carriage's front end. ramp_len puts the switch's trip point at the
// magnet over the spindle (rho = 0); homing.scad checks it.
ramp_z       = 3;
ramp_y0      = cp_rack_y - c_mod;    // the rack's tooth tips
ramp_y_root  = cp_rack_y + 1.25 * c_mod;   // tooth roots: beyond this the rack is solid and the pinion is not
ramp_y1      = cp_rack_y + rack_bottom;

// How far the ramp pushes the disk down for the magnet at radius r: the deepest any point of the ramp's footprint
// over the disk reaches below its free top face (the disk is rigid, so it goes down by that much).
cone_gap = (motor_len + shaft_len - cp_thick) - (sw_z0 + sw_free_h + cone_h);   // free cone top to the pinion's (and rack's) bottom face
ramp_x0  = rack_c1 - 2.5 * cp_pitch;   // the lead-in starts above the middle of a rack tooth (tooth centres are rack_c1 - (k + 1/2) pitch)
// length for the trip (the disk down sw_free_h - sw_op_h) to come with the magnet over the spindle: at rho = 0 the ramp
// meets the disk where its flat top ends (the chamfer starts) at the tooth tips, x = sqrt(r^2 - tip_y^2), and must be
// that deep there
ramp_len = ramp_z * (sqrt((cone_d / 2 - cone_ch) ^ 2 - ramp_y0 ^ 2) - ramp_x0) / (sw_free_h - sw_op_h + cone_gap);
function ramp_drop(xc) = xc < ramp_x0 ? 0 : min((xc - ramp_x0) / ramp_len, 1) * ramp_z;
function cone_down(r) = max(concat([0], [for (xc = [ramp_x0 : 0.05 : rack_c1], yc = [ramp_y0 : 1 : ramp_y1])
    let (rr = norm([r + xc, yc]))
    if (rr <= cone_d / 2) ramp_drop(xc) - cone_gap - max(0, rr - (cone_d / 2 - cone_ch))]));
rho_mesh     = rack_teeth * cp_pitch / 2 - rack_c1 + (rack_teeth % 2 == 1 ? cp_pitch / 2 : 0);   // a carriage position where the rack teeth line up with the pinion at spin 0

// Kinematics, for the firmware (firmware/stepper-test keeps its own copy of these numbers). Y drives the ring gear (the
// arm angle), X the centre pinion. The rack is fixed to the arm, so the carriage moves only when the centre pinion turns
// relative to the arm: turning the arm with X held still rolls the rack round the pinion and slides the carriage. To hold
// the radius, X must follow the arm by g1/g2 of every Y step (2/9: exact, from the tooth counts, whatever the
// microstepping, provided both drivers use the same). Its sign depends on motor and DIR polarity, so is found by test.
//   theta = Y / t_steps_per_deg          rho = rho_home + (X - couple_ratio * Y) / r_steps_per_mm   (sign to be tested)
motor_steps     = 200 * 16;                                  // full steps x microsteps per motor revolution
rack_per_rev    = cp_teeth * cp_pitch;                       // mm of rack per centre-pinion turn relative to the arm
r_steps_per_mm  = motor_steps / rack_per_rev;                // X steps per mm of radius
t_steps_per_deg = motor_steps * g2_teeth / g1_teeth / 360;   // Y steps per degree of arm
couple_ratio    = g1_teeth / g2_teeth;                       // X steps per Y step that hold the radius
rho_per_deg     = rack_per_rev / 360;                        // radius drift per degree of arm with X held still
rho_home        = 1.2;   // radius where homing zeroes X: the switch closes again going out (homing.scad checks this)
// Rail bolt pattern, fixed: the ring gear's insert pockets and the rails' bolt holes must stay compatible
// whatever the rack, pinion or rail dimensions do. The position is constrained (insert and counterbore walls,
// below), never derived: arm_bolt_x along the arm, arm_bolt_y from the arm axis to each rail's bolt line.
arm_bolt_y   = 21.27;
rail_bolt_u  = arm_bolt_y - arm_hw;                                  // bolt line, from the rail's inner face
arm_wall     = 1;                                                    // minimum plastic round an insert pocket or counterbore

lip_top_z    = g_z + g_thick + g2_lip_t;
shaft_tip_z  = m1_h + motor_len + shaft_len;
cp_z0        = shaft_tip_z - cp_thick;                              // pinion top flush with the shaft tip
rail_top_z   = shaft_tip_z + 1;
car_z0       = rail_top_z + carriage_clr;                           // carriage plate underside
rail_h       = rail_top_z - lip_top_z;
assert(car_boss_h <= car_z0 - shaft_tip_z - 0.3 + 1e-6, "Magnet ring would come within 0.3 mm of the shaft tip");
assert(cp_z0 - ramp_z >= lip_top_z + 0.3, "Homing ramp would foul the ring gear lip");
assert(ramp_x0 + ramp_len <= rack_c1, "Homing ramp must finish before the carriage's front end");
arm_bolt_tip = lip_top_z + rail_h - arm_cb - arm_bolt_L - g_z;   // bolt tip, above the gear's underside
arm_insert_z = max(0, arm_bolt_tip - 1);                         // insert bottom: tip sits 1 mm inside it
arm_pocket_h = arm_insert_z + arm_insert_len + arm_insert_relief;
assert(arm_bolt_tip > 0 && arm_pocket_h < g_thick, "Rail bolt does not line up with an insert inside the ring gear");
// Rail: the head counterbore (narrowest at the rail top, where the diamond has tapered back to rail_w) must leave
// arm_wall to the rail's inner face and to the start of the ridge, and the floor under it must be solid
arm_cb_r = (screw_head_d + screw_tol) / 2;
assert(rail_bolt_u - arm_cb_r >= arm_wall,
       str("Rail counterbore leaves only ", rail_bolt_u - arm_cb_r, " mm to the rail's inner face; need ", arm_wall));
assert(rail_w - rail_bolt_u - arm_cb_r >= arm_wall,
       str("Rail counterbore leaves only ", rail_w - rail_bolt_u - arm_cb_r, " mm to the rail's outer edge; need ", arm_wall));
assert(rail_h - arm_cb >= arm_wall, "Rail counterbore leaves too thin a floor");
// Ring gear: the insert pocket must leave arm_wall to the bearing seat, the tooth roots and the edges of the
// windows either side of the bolt pair (the slot between the pair, and the first top/bottom window).
// Distances to the straight window edges are taken square to the edge, which holds while the foot of the
// perpendicular falls within the window's radial span (true here).
arm_R  = sqrt(arm_bolt_x ^ 2 + arm_bolt_y ^ 2);
arm_th = atan2(arm_bolt_y, arm_bolt_x);
arm_ins_r = arm_insert_d / 2;
ring_boss_r    = arm_ins_r + ring_boss_wall;   // full-height boss round each arm bolt
assert(arm_R - arm_ins_r - (brg_od / 2 + brg_fit / 2) >= arm_wall, "Rail insert pocket too close to the bearing seat");
assert(g2_root_d / 2 - arm_R - arm_ins_r >= arm_wall, "Rail insert pocket too close to the tooth roots");
assert(arm_R * sin(arm_th - ring_slot_deg / 2) - arm_ins_r >= arm_wall, "Rail insert pocket too close to the slot between the bolt pair");
assert(arm_R * sin(ring_solid_deg - arm_th) - arm_ins_r >= arm_wall, "Rail insert pocket too close to the lightening window");
assert(cp_z0 >= lip_top_z, "Pinion would foul the ring gear lip");
assert(arm_len <= bed, "Arm longer than the print bed");
assert(arm_half >= rho_max + 10, "Arm too short for the carriage travel");
