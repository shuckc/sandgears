include <config.scad>
use <parts/pinion.scad>
use <parts/ring_gear.scad>
use <parts/base.scad>

// Printable parts laid out flat on the bed, 10 mm apart.
// Motors and the bearing are bought parts and are not included.
gap = 10;

RingGear();

translate([g2_od/2 + gap + g1_od/2, 0, 0])
    Pinion();

// Base plate: left edge flush with the ring gear, row below it, bottom face on the bed
translate([base_margin - g2_od/2, -g2_od/2 - gap - base_margin, base_depth])
    Base();
