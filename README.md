# sandgears

A dual-stepper polar arm for drawing sand patterns with a magnet, in the style of
Dune Weaver. The arm's rotation axis is a lifted NEMA 17
at the centre; a herringbone ring gear rides on an 80x100x10 bearing around that motor and is driven by a
second NEMA 17 with a herringbone pinion. Firmware supplied for the ATmega1284P-based Anet stepper controller board,
embedding a number of pattern generators triggered by a push button.

Licenses: hardware CERN OHL v2 (Permissive), software MIT. See [Licence](#licence).

![Assembly](images/assembly.png)

In 3D: [stl/assembly.stl](stl/assembly.stl) (GitHub shows it in its STL viewer).

## Printable parts

![Print layout](images/print_layout.png)

| Part | File |
|---|---|
| Pinion (D-bore for the 5 mm shaft, 4.5 mm across the flat) | `parts/pinion.scad` |
| Ring gear (presses onto the bearing OD) | `parts/ring_gear.scad` |
| Base plate with 4 risers per motor (M3 heat-set insert pockets) and diagonal M3 slots for mounting in an enclosure | `parts/base.scad` |
| Bracket (collar round the lifted motor, plate over the driving motor) | `parts/bracket.scad` |
| Radial carriage (see below): 2x rail, rack carriage, centre pinion | `parts/arm.scad`, `parts/carriage.scad`, `parts/center_pinion.scad` |
| Top plate (retains the lifted motor, holds the homing switch) | `parts/top_plate.scad` |
| Bearing seat (between the bracket and the top plate: carries the bearing's inner race) | `parts/bearing_seat.scad` |
| Homing disk ("cone": slides on the lifted motor's shaft, presses the homing switch) | `parts/cone.scad` |

Bought parts:

- 2x NEMA 17 stepper motor (`parts/motor.scad`)
- 1x 80x100x10 bearing (`parts/bearing.scad`)
- 1x 15 x 3 mm disc magnet, pressed into the carriage (`parts/magnet.scad`)
- 1x 20 mm steel ball, the one the magnet drags through the sand (`parts/ball.scad`, `ball_d` in `config.scad`)
- 1x WK1-X micro switch, the homing limit switch (`parts/microswitch.scad`), with 2x M2 x 3 x 3.2 heat-set inserts
  to hold it
- 1x Anet V1.0-style 3D-printer controller board (ATmega1284P, 12 V supply; see
  [Controller firmware](#controller-firmware-and-tools))
- 8x M3 riser bolts into M3x6 heat-set inserts
- 4x M3 rail bolts into M3x6 heat-set inserts in the ring gear
- 8x motor mounting screws

See `fasteners.md` for the screw stock.

## Radial carriage

Modelled on the Dune Weaver "pro" arm. Two one-piece rails with diamond ("<__>") outer edges lie across the
ring gear, each bolted down with two M3 bolts into heat-set inserts pushed into the gear's printed top. A rack
carriage rides on the rails, its skirts hooking under the diamond edges so it cannot lift off, with a 15 x 3 mm
disc magnet pressed into a pocket in its underside. A small pinion on the lifted motor's shaft drives the rack, so
the magnet radius follows (pinion angle - arm angle) and the ring gear sets the polar angle.

The rack tail sweeps out the far side of the centre, so the arm must be about 2 x reach + 24 mm long. The arm is
250 mm (`arm_len`, limited by the 256 mm Bambu A1 bed), giving a magnet-axis reach of 109 mm (the 15 mm magnet then reaches 116 mm).

## Homing switch

There is a single limit switch, and it only senses the carriage moving inwards. A WK1-X micro switch sits on the
top plate beside the lifted motor's shaft, with its lever reaching under the shaft. A printed homing disk (the
"cone", `parts/cone.scad`) floats on the shaft with a sleeve to guide it, resting on the lever tip, which holds it up. Under the back of the rack hangs a solid wedge, the homing ramp. As the carriage drives inwards
and the magnet passes over the spindle, the ramp rides onto the disk's chamfered edge and pushes it down, and the
lever trips the switch. `ramp_len` in `config.scad` is sized so the trip comes at a magnet radius of 0.

Because the disk is round and centred on the shaft, the switch fires the same way whatever the arm's angle: the
ramp turns with the arm and meets the disk wherever it is. Moving outwards never presses the switch, so it
is a one-way end-of-travel sensor: homing always runs inwards, steps until the switch opens, then backs out until
it closes again and zeroes the radius there (`rho_home`, 1.2 mm). The ramp only reaches the disk inside the
pattern's centre, so patterns never press it. `make check` includes clash checks for the switch and disk against the
pinion, rails, top plate, motor and bearing seat.

The disk tilts a little on the shaft, so the trip point varies by about 1.6 mm once per turn of the arm: it trips
early where the ramp sits straight over the lever, and late opposite. The firmware's `home all` turns this to
advantage. It probes the trip at 8 arm angles and fits the once-per-turn curve, so the one switch zeroes both axes:
the earliest-trip direction becomes arm angle 0 and the mean release becomes radius 0 (see
[firmware/MOTION-PLAN.md](firmware/MOTION-PLAN.md#homing-radius-and-arm-angle-from-one-switch)).

## Layout

| File | Purpose |
|---|---|
| `config.scad` | All dimensions, tooth counts and derived centre distance `r1` |
| `parts/*.scad` | One module per part; each renders on its own |
| `assembly.scad` | Whole assembly |
| `print_layout.scad` | Printable parts laid out flat on the bed |
| `parts/test_coupon.scad` | Tolerance coupon: sweeps of clearance-hole, insert-pocket and counterbore sizes to print before the real parts |
| `placed.scad` | Every part in its assembled position, shared by the assembly and the checks |
| `checks/clash.scad`, `scripts/check.sh` | Interference and bed-fit checks behind `make check` |

## Build

Requires [OpenSCAD](https://openscad.org) and the [BOSL2](https://github.com/BelfrySCAD/BOSL2) library
(in `~/Documents/OpenSCAD/libraries`).

```
make          # STLs in stl/, previews in images/
make stl
make images
make check    # compile, interference and bed-fit checks (scripts/check.sh)
make clean
```

## Gear sizing

`r1` (the motor spacing) is computed from the tooth counts with BOSL2's `gear_dist()`, so edit `g_mod`,
`g1_teeth` and `g2_teeth` in `config.scad` and everything follows. The ring gear's tooth roots must clear
the bearing's 100 mm OD plus a 3 mm wall; an assert in `config.scad` reports the minimum tooth count (30 deg helix).

| Module | Minimum ring-gear teeth | Minimum PCD |
|---|---|---|
| 1 | 94 | 109 mm |
| 1.25 | 76 | 110 mm |
| 1.5 | 64 | 111 mm |
| 2 | 49 | 113 mm |

Current: module 1.5, 20/90 teeth, 34.6/155.9 mm PCD (BOSL2 helical gears are sized by normal module, so PCD = mod x teeth / cos 30 deg), 4.5:1, `r1` = 95.6 mm.

## Controller firmware and tools

The motors are driven by an Anet V1.0-style 3D-printer board (ATmega1284P) running `firmware/stepper-test`,
with a lookahead motion planner and on-board pattern generators; the design is in
[firmware/MOTION-PLAN.md](firmware/MOTION-PLAN.md).

### Software overview

![The web player in click mode](images/webui.gif)

The web player in click mode, recorded against the simulated board: each click on the table queues a point
(numbered, with the path the magnet will take), and the points disappear as the magnet (the blue ring) reaches
them at the ball speed.

| Piece | Where | What it does |
|---|---|---|
| Firmware | `firmware/stepper-test` | Text command interface over USB serial at 115200 baud (`help` lists the commands). The board's X driver turns the centre pinion (radius) and Y turns the ring gear (arm angle). |
| ↳ moves and homing | `stepper-test.ino`, `calib.ino` | Raw per-axis moves for jogging, `home` / `home all`, and settings saved in EEPROM (speeds, accelerations, inversions, `autohome`, `playnext`). The coupling between the axes is compensated: turning the arm rolls the rack round the pinion, so X follows 2/9 of every Y step to hold the radius. |
| ↳ motion planner | `motion.ino` | Polar points (`P <deg> <mm>`, or streamed `pt` lines in a `job`) are split into short segments and run through a 16-block lookahead planner, so the magnet keeps its speed through gentle bends and slows only where it has to. A 72-point buffer keeps playback smooth through USB hiccups. `!` stops at once, and `hold` / `resume` pause and continue. |
| ↳ playback | `play.ino` | `gen <name> …` runs an on-board generator. The play button (or `next`) steps through the presets, and the D1 LED shows when the table is ready. |
| Pattern generators | `firmware/libraries/sandgen` | Shared C++ library: farris, wigglyspiral, star, spokes, spiralband, spiral, heart, fermat, spirograph and rose. Each has named parameters with ranges and defaults. The same code builds into the firmware and into `genpts` on the PC. |
| `genpts` | `firmware/tools` | Runs the generators on the PC to write points for previews. |
| `sgterm` | `firmware/tools/sgterm.py` | Serial terminal with line editing, history and tab completion. Ctrl-C sends the immediate stop, and reconnecting keeps the board's position. |
| Web player | `firmware/tools/sgweb.py`, `sgweb.html` | `sgterm --web` serves a page on :8080 that loads and previews theta-rho (`.thr`) files or the on-board generators, then streams them to the table with flow control. It has its own console and a Home all button. |
| Simulated board | `firmware/tools/sgmock.py` | A stand-in for the board behind a fake serial port, for trying the web player without the table: answers status, streamed and click jobs and stops the way the firmware does, and moves the magnet at the ball speed. |
| Screen recording | `firmware/tools/sgshot.py` | Drives the web player on the simulated board in headless Chrome and records `images/webui.gif` (needs Pillow and Google Chrome or Chromium). |

```
arduino-cli compile --libraries firmware/libraries -b MightyCore:avr:1284:variant=modelP,clock=16MHz_external,BOD=4v3,bootloader=uart0,pinout=sanguino,eeprom=keep,baudrate=default firmware/stepper-test
arduino-cli upload  ... -p /dev/ttyUSB0          # over USB, through the urboot bootloader
make -C firmware/tools genpts                      # the pattern generators on the PC (previews)
python3 firmware/tools/sgterm.py --web             # serial terminal + web pattern player on :8080
```

`sgterm` needs pyserial, and `--web` needs aiohttp (`firmware/tools/requirements.txt`). After power-up, run
`home all` (or the web page's Home all) before playing patterns: it zeroes the radius and the arm angle from
the homing switch, and ends at `P 0 0`. For unattended use (both saved on the board): `autohome 1` runs it at
every power-up, and `playnext 1` makes a normally-closed button on the E_T (extruder thermistor) contacts play
the next preset each time it is pressed (`playnext 2` for a normally-open one; `next` does the same by hand).

## Licence

The hardware design is open hardware under the **CERN Open Hardware Licence v2, Permissive**
(CERN-OHL-P-2.0, [LICENSE-HARDWARE](LICENSE-HARDWARE)); the software is under the **MIT licence**
([LICENSE](LICENSE)).

| Covered by | What |
|---|---|
| CERN-OHL-P-2.0 | the OpenSCAD design and its checks (`*.scad`, `parts/`, `checks/`), the generated STLs and images (`stl/`, `images/`), and the build notes (`fasteners.md`) |
| MIT | everything under `firmware/` (controller firmware, pattern generators, `sgterm` and its web player), `scripts/` and the `Makefile` |
| Neither | `NEMA-17-42mm-GM42BYG-Stepper-Motor-drawing.jpg`, the motor maker's drawing, kept for reference |

The pattern generators in `firmware/libraries/sandgen` are written from the curves' mathematical
definitions. The choice of patterns was inspired by Mark Roland's
[sand-table pattern maker](https://github.com/markroland/sand-table-pattern-maker), whose code is under
its own licence (CC BY-NC-SA 4.0) and is not included here.
