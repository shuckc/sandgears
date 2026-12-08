include <../config.scad>

// Tolerance coupon: print it with the same settings as the real parts, then try your screws and inserts
// in each hole and note which size to put in config.scad. Hole diameters are engraved beside each hole.
//   THRU   M3 bolt clearance holes, straight through
//   INS M3 pockets for M3x6x4.2 heat-set inserts, same depth as the risers (insert + 1 mm relief)
//   CBORE  head counterbore over a 3.2 clearance hole, same depths as the bracket (try the cap and the
//          dome head screws; the dome head size is not recorded yet)
//   INS M2 pockets for M2 inserts up to 4 mm long
thru_d   = [3.0, 3.1, 3.2, 3.3, 3.4, 3.5];
ins3_d   = [3.8, 3.9, 4.0, 4.1, 4.2];
cbore_d  = [5.4, 5.6, 5.8, 6.0, 6.2];
ins2_d   = [2.8, 2.9, 3.0, 3.1, 3.2];
t        = 9;       // plate thickness
pitch    = 13;      // hole spacing
row_pitch = 15;
x0       = 24;      // first hole centre
txt      = 3;
engrave  = 0.6;

// one decimal place, so 3 reads as 3.0
function fmt(d) = str(floor(d), ".", round((d - floor(d)) * 10));

module label(s, x, y) {
    translate([x, y, t - engrave])
        linear_extrude(engrave + 1)
            text(s, size=txt, halign="center", valign="center");
}

module row(name, y, sizes) {
    label(name, 11, y);
    for (i = [0 : len(sizes) - 1])
        label(fmt(sizes[i]), x0 + i * pitch, y - 7);
}

module TestCoupon() {
    w = x0 + 5 * pitch + 6;
    h = 4 * row_pitch + 6;
    color("khaki")
    difference() {
        translate([0, -h + 6, 0])
            cube([w, h, t]);
        // labels
        row("THRU", 0, thru_d);
        row("INS M3", -row_pitch, ins3_d);
        row("CBORE", -2 * row_pitch, cbore_d);
        row("INS M2", -3 * row_pitch, ins2_d);
        // M3 clearance holes
        for (i = [0 : len(thru_d) - 1])
            translate([x0 + i * pitch, 0, -1])
                cylinder(h=t + 2, d=thru_d[i], $fn=48);
        // insert pockets, opening on the top face
        for (i = [0 : len(ins3_d) - 1])
            translate([x0 + i * pitch, -row_pitch, t - insert_depth])
                cylinder(h=insert_depth + 1, d=ins3_d[i], $fn=48);
        // counterbores over a clearance hole
        for (i = [0 : len(cbore_d) - 1])
            translate([x0 + i * pitch, -2 * row_pitch, 0]) {
                translate([0, 0, -1])
                    cylinder(h=t + 2, d=screw_d + screw_tol, $fn=48);
                translate([0, 0, t - riser_cb])
                    cylinder(h=riser_cb + 1, d=cbore_d[i], $fn=48);
            }
        // M2 insert pockets: M2x4 insert plus 1 mm relief
        for (i = [0 : len(ins2_d) - 1])
            translate([x0 + i * pitch, -3 * row_pitch, t - 5])
                cylinder(h=6, d=ins2_d[i], $fn=48);
    }
};

TestCoupon();
