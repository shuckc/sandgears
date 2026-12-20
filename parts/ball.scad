include <../config.scad>

// Steel ball that the magnet drags through the sand, above the table floor. Bought (or any ball bearing); shown in the
// assembly to make the mechanism clear. Centre at the origin.
module Ball() {
    color("silver")
    sphere(d=ball_d, $fn=64);
};

Ball();
