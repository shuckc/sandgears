include <../config.scad>

// Disc magnet, glued into the carriage's front end. Axis vertical, bottom face at z=0.
module Magnet() {
    color("dimgray")
    cylinder(h=magnet_h, d=magnet_d, $fn=64);
};

Magnet();
