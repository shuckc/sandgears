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
| Base plate with 4 risers per motor (M3 heat-set insert pockets) and diagonal M3 slots for mounting in an enclosure | `parts/base.scad` |
| Bracket (collar round the lifted motor, plate over the driving motor) | `parts/bracket.scad` |
| Radial carriage: 2x rail (`parts/arm.scad`), rack carriage (`parts/carriage.scad`), centre pinion (`parts/center_pinion.scad`) | see below |
| Top plate (retains the lifted motor, holds the homing switch) | `parts/top_plate.scad` |
| Bearing seat (between the bracket and the top plate: carries the bearing's inner race) | `parts/bearing_seat.scad` |

Bought parts: 2x NEMA 17 (`parts/motor.scad`), 1x 80x100x10 bearing (`parts/bearing.scad`), 8x M3 riser bolts into M3x6 heat-set
inserts, 4x M3 rail bolts into M3x6 inserts in the ring gear, 8x motor mounting screws (see `fasteners.md` for the stock).

## Radial carriage

Modelled on the Dune Weaver "pro" arm. Two one-piece rails with diamond ("<__>") outer edges lie across the
ring gear, each bolted down with two M3 bolts into heat-set inserts pushed into the gear's printed top. A rack
carriage rides on the rails, its skirts hooking under the diamond edges so it cannot lift off, with a 15 x 3 mm
disc magnet pressed into a pocket in its underside. A small pinion on the lifted motor's shaft drives the rack, so
the magnet radius follows (pinion angle - arm angle) and the ring gear sets the polar angle.

The rack tail sweeps out the far side of the centre, so the arm must be about 2 x reach + 24 mm long. The arm is
250 mm (`arm_len`, limited by the 256 mm Bambu A1 bed), giving a magnet-axis reach of 109 mm (the 15 mm magnet then reaches 116 mm).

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
the next preset each time it is pressed (`playnext 2` for a normally-open one; `next` does the same by hand). `firmware/esp32c3-avrisp` turns an ESP32-C3 into the ISP programmer used to put the
bootloader on the board.

## Licence

The hardware design is open hardware under the **CERN Open Hardware Licence v2, Permissive**
(CERN-OHL-P-2.0, [LICENSE-HARDWARE](LICENSE-HARDWARE)); the software is under the **MIT licence**
([LICENSE](LICENSE)).

| Covered by | What |
|---|---|
| CERN-OHL-P-2.0 | the OpenSCAD design and its checks (`*.scad`, `parts/`, `checks/`), the generated STLs and images (`stl/`, `images/`), and the build notes (`fasteners.md`) |
| MIT | everything under `firmware/` (controller firmware, pattern generators, the ESP32-C3 programmer, `sgterm` and its web player), `scripts/` and the `Makefile` |
| Neither | `NEMA-17-42mm-GM42BYG-Stepper-Motor-drawing.jpg`, the motor maker's drawing, kept for reference |

The pattern generators in `firmware/libraries/sandgen` are written from the curves' mathematical
definitions. The choice of patterns was inspired by Mark Roland's
[sand-table pattern maker](https://github.com/markroland/sand-table-pattern-maker), whose code is under
its own licence (CC BY-NC-SA 4.0) and is not included here.
