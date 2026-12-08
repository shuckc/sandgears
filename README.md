# sandgears

A dual-stepper polar arm for drawing sand patterns with a magnet, in the style of
Dune Weaver. The arm's rotation axis is a lifted NEMA 17
at the centre; a herringbone ring gear rides on an 80x100x10 bearing around that motor and is driven by a
second NEMA 17 with a herringbone pinion.

![Assembly](images/assembly.png)

## Printable parts

![Print layout](images/print_layout.png)

| Part | File |
|---|---|
| Pinion (D-bore for the 5 mm shaft, 4.5 mm across the flat) | `parts/pinion.scad` |
| Ring gear (presses onto the bearing OD) | `parts/ring_gear.scad` |
| Base plate with 4 risers per motor (M4 heat-set insert holes) | `parts/base.scad` |
| Bracket (collar round the lifted motor, plate over the driving motor) | `parts/bracket.scad` |
| Radial carriage: 2x rail (`parts/arm.scad`), rack carriage (`parts/carriage.scad`), centre pinion (`parts/center_pinion.scad`) | see below |
| Top plate (retains the lifted motor, carries the bearing's inner race) | `parts/top_plate.scad` |

Bought parts: 2x NEMA 17 (`parts/motor.scad`), 1x 80x100x10 bearing (`parts/bearing.scad`), 8x M4 bolts and
heat-set inserts (lengths are echoed by `assembly.scad`), 8x motor mounting screws.

## Radial carriage

Modelled on the Dune Weaver "pro" arm. Two rails screw across the ring gear's lip; a rack carriage rides
on them with the magnet pocketed in its underside, on the arm's centreline. A small pinion on the lifted
motor's shaft drives the rack, so the magnet radius follows (pinion angle - arm angle) and the ring
gear sets the polar angle. Travel is `rho_max` = 50 mm from the centre.

## Layout

| File | Purpose |
|---|---|
| `config.scad` | All dimensions, tooth counts and derived centre distance `r1` |
| `parts/*.scad` | One module per part; each renders on its own |
| `assembly.scad` | Whole assembly |
| `print_layout.scad` | Printable parts laid out flat on the bed |

## Build

Requires [OpenSCAD](https://openscad.org) and the [BOSL2](https://github.com/BelfrySCAD/BOSL2) library
(in `~/Documents/OpenSCAD/libraries`).

```
make          # STLs in stl/, previews in images/
make stl
make images
make clean
```

## Gear sizing

`r1` (the motor spacing) is computed from the tooth counts with BOSL2's `gear_dist()`, so edit `g_mod`,
`g1_teeth` and `g2_teeth` in `config.scad` and everything follows. The ring gear's tooth roots must clear
the bearing's 100 mm OD plus a 3 mm wall; an assert in `config.scad` reports the minimum tooth count.

| Module | Minimum ring-gear teeth | Minimum PCD |
|---|---|---|
| 1.0 | 109 | 109 mm |
| 1.25 | 88 | 110 mm |
| 1.5 | 74 | 111 mm |
| 2.0 | 56 | 112 mm |

Current: module 1.5, 20/90 teeth, 30/135 mm PCD, 4.5:1, `r1` = 95.6 mm.
