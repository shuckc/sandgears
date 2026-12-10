include <config.scad>
use <parts/pinion.scad>
use <parts/ring_gear.scad>
use <parts/base.scad>
use <parts/bracket.scad>
use <parts/top_plate.scad>
use <parts/bearing_seat.scad>
use <parts/center_pinion.scad>
use <parts/arm.scad>
use <parts/carriage.scad>

// Printable parts laid out flat on the bed, 10 mm apart (gears 20 mm).
// Motors and the bearing are bought parts and are not included.
gap = 10;
gear_gap = 20;   // between the two herringbone gears
base_gap = 20;   // between the herringbone gears and the base plate

RingGearPrint();

translate([g2_od/2 + gear_gap + g1_od/2, 0, 0])
    Pinion();

// Base plate: left edge flush with the ring gear, row below it, bottom face on the bed
translate([base_margin - g2_od/2, -g2_od/2 - base_gap - base_margin, base_depth])
    Base();

// Bracket, counterbores up: row below the base plate, left edge flush with the ring gear
translate([bracket_half - g2_od/2,
           -g2_od/2 - base_gap - 2*base_margin - gap - bracket_half, 0])
    Bracket();

// Bearing seat, lip up, and the top plate: right of the base plate
seat_x = -g2_od/2 + 2*base_margin + r1 + gap + seat_r;
plate_x = seat_x + seat_r + gap + bracket_half;
translate([seat_x, -g2_od/2 - base_gap - base_margin, 0])
    BearingSeat();
translate([plate_x, -g2_od/2 - base_gap - base_margin, 0])
    TopPlate();

// Radial carriage parts, to the right of the base plate row: 2x rail (250 mm, along X), carriage, centre pinion
rx = plate_x + bracket_half + gap;
translate([rx, g2_od/2 - rail_w - rail_ridge, 0])
    RailPrint();
translate([rx, g2_od/2 - 2*(rail_w + rail_ridge) - gap, 0])
    RailPrint();
translate([rx + arm_half, g2_od/2 - 2*(rail_w + rail_ridge) - 2*gap - 40, 0])
    CarriagePrint();
translate([rx + 2*arm_half - 20, -g2_od/2 + 20, 0])
    CenterPinion();
