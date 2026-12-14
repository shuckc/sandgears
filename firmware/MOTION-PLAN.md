# Motion plan: smooth playback, on-board generators

Status: **phases 1 to 4 built** (`stepper-test/motion.ino`, `libraries/sandgen`,
the web player streaming through it) and dry-run tested on the board: the
Farris curve (2 316 points) plays in 71 s at 25 mm/s with no underruns, versus
about 6 minutes point by point before. Differences from the plan below:

- raw X/Y moves and homing keep the per-axis engine (refused while the
  planner is busy); `P` and `T`/`R` moves go through the planner;
- the newest block always plans to end at rest (simpler; 16 blocks of
  lookahead make the difference negligible);
- the point buffer holds 72: points beyond 64 are queued but answered `ok`
  only as the queue drains, so the board always reads its serial input and
  `!` always gets through; the host keeps unanswered lines under 56 bytes
  (MightyCore's 64-byte receive buffer, not raised);
- `dry=1` on a job keeps the drivers off and restores the positions after,
  for testing timing without moving the table.
- the pattern centre is not the homing point: the switch trips at slightly
  different radii at different arm angles, so rho = 0 lies `rcentre` steps
  (saved, default 100, about 2 mm) outside the homing point, and the
  segmenter maps rho = rcentre + mm x 48.5 steps rather than using
  rho_home = 1.2 mm. Jobs default to full size at the rlimit radius, and the
  generators default to size 1.0.

## Homing: radius and arm angle from one switch

Measured on the table (slow 3 mm/s radial approaches at 16 arm angles): the
switch trips at a radius that varies once per arm turn, from 57 to 219 steps
inside the homing point, fitting a + b cos(theta) + c sin(theta) with
amplitude 79 steps (1.6 mm) and 16 steps rms scatter; it releases 73 to 143
steps further out. Where the arm's ramp sits over the switch lever the disk
is pushed straight down and trips early; elsewhere it tilts to its limit
first and trips later. A fast approach trips about 40 steps deeper, but the
release (which homing zeroes on) does not move.

So a plain `home X` gives a zero that depends on the arm's (unhomed) angle by
up to about 3 mm. `home all` (calib.ino) homes X, then probes the trip and
release at 8 arm angles and fits the curve: arm angle 0 becomes the
earliest-trip direction and R = 0 the mean release radius. It takes about
53 s; repeated from the same arm position the earliest-trip angle agreed to
about 1 degree and the mean release to 4 steps, and from two different
starting positions `P 0 0` returned the magnet to the same spot. The pattern
centre is `rcentre 161` steps outside the mean release, where the magnet sits
over the spindle.

Today every pattern point is one firmware move that starts and ends at rest,
and the host waits for `done:` before sending the next. The default Farris
curve at 100 mm radius is 2136 points about 35 motor steps apart, so the ball
never gets up to speed: about 6 minutes at an average of 4.6 mm/s, where a
steady 25 mm/s would take about 1.1 minutes.

This plan replaces that with a **firmware motion planner** (lookahead across
the next few points, so the ball keeps its speed through gentle bends and
slows only where it has to), fed by a **point source** that is either the
host streaming a `.thr` file or an **on-board pattern generator**. The board
can then play patterns on its own, and USB hiccups no longer stall motion:
the board always holds its own queue of planned moves.

## 1. Pipeline

```
 SOURCES                        POINT BUFFER          SEGMENTER        PLANNER           STEP PREP          STEPPER ISR
                                (theta, rho)                           (lookahead)       (10 ms slices)     (Timer1)

 host: "pt theta rho" ─┐
                        ├──►  PB  64 points  ──►  job transform  ──►  BB  16 blocks  ──►  SB  8 slices  ──►  step pulses
 polar generator ───────┤      polar-linear        + split            ball-speed           constant rate       X, Y motors
 cartesian generator ──►│                          + coupling         trapezoids           Bresenham
   (via xy→polar        │                          + rlimit check
    adapter)            │
 later: .thr from SD ───┘
```

Everything to the left of the point buffer produces points; everything to the
right turns points into motion. The point buffer is the one meeting place, so a
generator and a streamed file are indistinguishable to the planner.

Only X (radius) and Y (arm) go through the planner. Z and E keep the existing
per-axis engine, which stays available for jogging; homing stays as it is but
is refused while a job runs.

## 2. Coordinates and conventions (unchanged from today)

| Quantity | Meaning | Scale |
|---|---|---|
| theta | pattern angle, radians, cumulative (may exceed 2π) | |
| rho | pattern radius, 0 centre … 1 edge | |
| T | arm angle in Y motor steps | 40 steps/degree (14 400 per turn) |
| R | radius in rack steps | 48.5044 steps/mm; R = 0 at rho_home = 1.2 mm |
| Y | arm motor position | Y = T |
| X | radius motor position | X = R + couple·round(2·T/9) + rBase |

Between two consecutive points the path is **linear in theta and rho**, i.e.
a spiral segment (the Sisyphus / Dune Weaver convention for `.thr`). Because
T and R are linear in theta and rho, and X and Y are linear in T and R, every
pattern segment is a **straight line in motor (X, Y) step space**. That is
what lets the planner work like an ordinary two-axis Cartesian planner.

## 3. Pattern sources

### 3.1 Streamed points (host)

`pt <theta> <rho>` lines, one point each, into the point buffer. Used for
`.thr` files and for any pattern the host generates. Flow control in §7.

### 3.2 Generators: polar-native and cartesian

A generator is a small C++ object with parameters that yields points one at a
time on demand (no stored path). There are two kinds:

```cpp
struct PolarPoint { float theta, rho; };

class PolarGenerator {           // shapes defined in polar: emit points directly
 public:
  virtual bool next(PolarPoint &p) = 0;     // false when finished
};

class CartesianGenerator {       // shapes defined in x/y (table radii)
 public:
  virtual bool next(float &x, float &y) = 0;
};
// CartesianAdapter wraps a CartesianGenerator into a PolarGenerator:
//  - subdivides each x/y chord to <= max_chord (default 0.01 of the radius),
//    so the spiral segments the machine draws stay on the straight x/y line
//  - converts to (theta, rho), unwrapping theta so it is cumulative
//  - drops points closer than min_step to the last one
```

**Why polar-native matters here.** On this machine a straight line in
(theta, rho) is free: it is what the motors do between two points. A shape
defined in polar (a spiral, a rose, a radial spoke) only needs points dense
enough in *theta* for the curvature, often far fewer than its x/y version,
and is reproduced exactly where it is linear in theta and rho (spirals,
spokes, circles). A shape defined in x/y needs the adapter's subdivision,
because a straight x/y line is a curve in polar. Tools that build every
pattern in x/y and convert at export go polar → x/y → polar even for shapes
that are polar by nature, which is lossy and adds points.

Polar-native generators sample by angle with a step chosen so that the ball
path per step stays under ~1 mm at the outer radius (e.g. 1° for rho near 1
at 100 mm, coarser where rho is small or the shape is linear in theta).

### 3.3 The generators (built and validated)

Ten generators in `firmware/libraries/sandgen`, each written from the
mathematical definition of its curve (the choice of patterns was inspired by
Mark Roland's sand-table pattern maker, whose CC BY-NC-SA code is not used).
Each streams: a few floats of state, no stored path, one point per `next()`
call. Sizes are fractions of the drawing radius. `genpts --stats` with
defaults (rho and length in radii of the drawing area):

| Generator | Kind | Points | rho | Turns | Length | Definition |
|---|---|---|---|---|---|---|
| Farris curve | cartesian | 2 316 | 0.16–0.88 | 1.1 | 16 | Farris's mystery curve, z = e^(ipt) + e^(iqt)/2 + i·e^(ist)/3; defaults 1, 6, −14 (five-fold) |
| Wiggly spiral | **polar** | 6 481 | 0–0.92 | 18 | 59 | Archimedean spiral inwards, radius modulated by a sine of whole periods per turn |
| Star | cartesian | 6 745 | 0–1 | 20 | 66 | a growing star: corners alternate between two radii, joined by straight edges |
| Spokes | cartesian | 9 169 | 0–1 | 1.1 | 62 | sine-wave radii, alternately outwards and inwards |
| Spiral band | **polar** | 1 082 | 0.08–0.98 | 9 | 57 | a square wave along an Archimedean spiral: radial rungs and runs along the band's edges |
| Polygon spiral | cartesian | 6 335 | 0–1 | 20 | 62 | Archimedean spiral of straight sides, `sides` per turn |
| Heart spiral | cartesian | 9 171 | 0.02–0.89 | 24 | 69 | the heart curve x = 16 sin³t, y = 13 cos t − 5 cos 2t − 2 cos 3t − cos 4t, shrinking each turn |
| Fermat's spiral | **polar** | 2 162 | 0–0.95 | 6.5 | 48 | r = c·θ^power, both arms (power 0.5 Fermat, 1 Archimedean) |
| Spirograph | cartesian | 9 817 | 0.19–0.90 | 11 | 55 | hypotrochoid / epitrochoid: a toothed wheel rolling inside or outside a ring |
| Rose | **polar** | 2 881 | 0–0.90 | 9 | 26 | rhodonea r = cos(n/d·θ) |

Observations:

- **Polar where the shape is polar.** Wiggly spiral, Spiral band, Fermat and
  Rose emit theta and rho directly; their spiral runs and radial rungs are
  drawn exactly by the table.
- **"Computed in polar" is not enough.** Star and Polygon spiral place their
  corners in polar, but their look comes from straight x/y edges (the star's
  points, the spiral's sides). Emitting the corners as polar points would
  round every edge into a spiral arc, so they go through the adapter.
- **Cost on the board** (pattern-maker ports measured, rewrite similar):
  about 17 KB of flash over an empty sketch, most of it the float maths
  library (sin, cos, atan2, pow) which the motion planner needs anyway. RAM:
  about 2.3 KB as prototyped; moving the parameter tables to flash
  (PROGMEM), sharing one cartesian adapter and keeping only the active
  generator's state would bring it under 1 KB. Time per point: to be
  measured with `examples/benchmark` on the board; the planner needs about
  25 to 50 points a second.

### 3.4 Generator parameters and the web preview

Each generator carries a parameter table (name, label, min, max, default,
step), exposed by `gen list` / `gen params <name>`, so the web page builds
its forms. Today the web page reads them from `genpts --list`.

The web page must draw a generator's pattern before it plays. Rather than
keep a second copy of each formula in Python, the generators are written as
**plain portable C++ with no Arduino dependencies**
(`libraries/sandgen`, using `float` throughout), compiled both into the
firmware and into a small host program, `genpts` (`make -C firmware/tools`),
that prints the points as `.thr`. The web app already runs `genpts` for its
presets and previews (it builds it when missing), so the preview and the
table come from the same code.

## 4. Buffers

| Buffer | Holds | Size | Producer → consumer |
|---|---|---|---|
| RX | serial bytes | 128 B (raised from MightyCore's 64 with `-DSERIAL_RX_BUFFER_SIZE=128`) | USB → command parser |
| **PB** point buffer | polar points | 64 × 8 B = 512 B | sources → segmenter |
| **BB** planner blocks | straight motor-space moves with speed limits | 16 × 48 B ≈ 770 B | segmenter → step prep |
| **SB** step slices | constant-rate runs of steps, ~10 ms each | 8 × 12 B ≈ 100 B | step prep → ISR |

Total ≈ 1.5 KB of the 16 KB SRAM (about 1 KB is used today).

### 4.1 PB entry (point buffer)

| Field | Type | Meaning |
|---|---|---|
| theta | float | radians, cumulative, as the source produced it (before the job transform) |
| rho | float | 0..1 (values outside are clipped at enqueue and counted) |

A separate end-of-source flag (not per entry) says no more points will come,
so the planner may bring the last block to rest.

### 4.2 BB entry (planner block)

| Field | Type | Meaning |
|---|---|---|
| steps_x, steps_y | uint32 | step counts, absolute |
| dir_bits | uint8 | direction of X, Y |
| step_event_count | uint32 | max(steps_x, steps_y): Bresenham major count |
| millimeters | float | **ball path length** of the segment, mm (§5.2) |
| acceleration | float | mm/s², the most this block allows (§5.3) |
| nominal_speed_sqr | float | (mm/s)², the block's cruise speed limit (§5.3) |
| max_entry_speed_sqr | float | (mm/s)², junction limit with the previous block (§5.4) |
| entry_speed_sqr | float | (mm/s)², as planned |
| k_x, k_y | float | signed steps per mm (steps / millimeters), for junction and rate maths |
| flags | uint8 | recalculate, nominal-length reached, last-of-job |
| point_index | uint32 | which pattern point the block ends on, for progress reports |

Speeds are planned in **ball millimetres per second at the sand**, so "25
mm/s" means the same thing at the centre and the edge. Motor limits enter as
caps on each block (§5.3).

### 4.3 SB entry (step slice)

| Field | Type | Meaning |
|---|---|---|
| n_steps | uint16 | major-axis steps in this slice |
| cycles_per_tick | uint16 | Timer1 period for this slice (with prescaler bits) |
| block_ref | uint8 | which block's Bresenham counts to use |

Step prep (main loop) walks the current block's speed profile in 10 ms
pieces and writes slices; the ISR only counts and steps, so it never does
floating point or square roots.

## 5. Planning

### 5.1 Segmenter: point → block

For each new point *i* (with the previous point *i−1*):

1. **Job transform** to machine coordinates:
   `deg = sign·degrees(theta) + rotation + turns_offset·360`,
   `T = round(deg·40)`, `R = round((rho·rmax_mm − rho_home)·48.5044)`.
   `turns_offset` is fixed at job start so the first point is the nearest
   copy of itself to the arm's current angle (as the web player does now).
2. **rlimit check**: if R exceeds rlimit, the job stops with an error *before*
   the block is queued. The previous block was already planned to come to
   rest if nothing follows, so this ends in a controlled stop, not a jolt.
3. **Split** the segment so each piece turns the arm by at most 3° (120 Y
   steps) and moves the ball at most 1.5 mm. That keeps the ball speed nearly
   constant within a piece even where rho changes a lot along a spiral, and
   keeps junctions gentle on long spiral runs.
4. **Motor targets**: `Y = T`, `X = R + couple·round(2·T/9) + rBase`, from
   the **absolute** T and R of the piece end (so rounding never accumulates);
   the block's step counts are the differences from the previous piece.

### 5.2 Ball path length

For a spiral piece from (ρ0, θ0) to (ρ1, θ1), in mm:

`L = sqrt( (ρ1 − ρ0)² + (ρ̄·(θ1 − θ0))² )`, with ρ̄ = (ρ0 + ρ1)/2,

and `L_eff = max(L, |θ1 − θ0|·r_min)` with r_min = 2 mm, so a pure rotation at
the centre (L ≈ 0) still gets a sensible, finite time instead of an infinite
speed.

### 5.3 Per-block limits

With `k_i = steps_i / L_eff` (steps per mm of ball path for motor i):

- cruise: `v_nom = min( v_ball, min_i vmax_i / k_i )` — the requested ball
  speed, unless a motor would exceed its maximum step rate (near the centre
  the arm must spin fast to keep ball speed, so there the arm's limit wins and
  the ball slows down);
- acceleration: `a_block = min( a_ball, min_i amax_i / k_i )`.

`vmax_i` and `amax_i` are the existing per-axis `speed` and `accel` settings
(steps/s, steps/s²); `v_ball` and `a_ball` are new settings in mm/s and mm/s².

### 5.4 Junction speed (per-axis velocity jump)

Where block *a* meets block *b*, motor *i*'s velocity changes from
`v·k_ai·s_ai` to `v·k_bi·s_bi` (s = direction sign). Allow each motor an
instantaneous change of at most `J_i` steps/s (a "jerk" setting, default
300 steps/s, tuned by testing):

`v_junction = min_i  J_i / | k_bi·s_bi − k_ai·s_ai |`   (no limit for a motor whose term is 0)

`max_entry_speed = min(v_junction, v_nom_a, v_nom_b)`. Collinear blocks get
the full speed; a reversal of either motor forces a near stop. (This is
Marlin's classic jerk model applied per motor, which suits limits that are
per motor. GRBL's junction-deviation model is an alternative if this proves
rough on tight curves.)

### 5.5 Lookahead

Whenever a block is added, re-plan the queue (GRBL's two-pass method,
reimplemented: GRBL is GPLv3, and this repository's software is MIT):

1. **Backward pass** from the newest block, whose exit speed is 0 unless the
   source has more points already in PB: each block's entry speed is the
   smaller of its junction limit and what can still be braked to the next
   block's entry speed within this block: `v² ≤ v_next² + 2·a·L`.
2. **Forward pass** from the block being executed: each entry speed is also
   limited by what can be reached accelerating from the previous block's
   entry: `v² ≤ v_prev² + 2·a·L`.
3. Mark blocks whose speeds can no longer change, so later passes stop early.

Each block then has a trapezoid (or triangle): accelerate from entry speed,
cruise at `v_nom`, decelerate to the next block's entry speed.

How much lookahead is needed: braking from 25 mm/s at 100 mm/s² takes
3.1 mm, i.e. 2 to 4 blocks of 1 to 1.5 mm. 16 blocks gives a comfortable
margin, and the newest block always ends at rest, so the machine can always
stop safely if the source runs dry.

### 5.6 Step generation

- **Step prep** (main loop) takes the current block's trapezoid and, every
  10 ms of motion, writes a slice: how many major steps and at what constant
  rate. Speed changes in 10 ms steps, which is smooth at these speeds and
  keeps all maths out of the interrupt.
- **Stepper ISR** (Timer1, compare-match, period = `cycles_per_tick`): one
  tick per major step; Bresenham decides whether X and/or Y steps on this
  tick; step pins are raised and lowered within the ISR (≥ 2 µs pulse for the
  A4988s). Direction pins are set at block boundaries.
- **Budget**: Y at 1 600 steps/s today; the design allows up to ~10 k
  ticks/s, at about 15 µs per tick, i.e. ≤ 15 % of the CPU. Planning a block
  (a few square roots) is about 1–2 ms, and 25 to 50 blocks/s is about 5 %.

## 6. Job control

| Command | Effect |
|---|---|
| `job rmax=<mm> rot=<deg> mirror=0\|1 speed=<mm/s>` | start a streamed job with this transform; then `pt` lines |
| `job … click=1` | an interactive job (the web page's click-to-move): a `pt` beyond 64 queued is refused with `? queue full` instead of waiting; the job stays open, resting at the last point, until `end` or `stop` |
| `pt <theta> <rho>` | add a point (streamed jobs) |
| `end` | no more points: finish when the buffers drain |
| `gen <name> [param=value …] [rmax=… rot=… mirror=… speed=…]` | start a job fed by an on-board generator |
| `gen list`, `gen params <name>` | generator catalogue for the web page |
| `hold` / `resume` | feed hold: decelerate along the path to rest (re-plan with exit 0), keep the queue; resume continues |
| `stop` | hold, then flush PB, BB and SB; positions stay exact |
| `!` | immediate abort, as today (no ramp; may lose physical steps at speed) |

Reports (one line each, for the web app and `sgterm`):

- `job: started <source>`, `job: done <points> points <seconds> s`
- `job: idle at point <N> <position>` once when an open job has caught up
  and come to rest (no progress lines while it waits)
- `job: point <index> T=<T> R=<R>` at about 5 Hz, for progress and the
  position marker
- `job: starved` when the source can't keep up and the planner has come to
  rest at the end of its queue (normal operation resumes when points arrive)
- `job: error <reason>` (rlimit, bad point, overflow)

`P`, `T`/`R` polar moves become one-block jobs through the same planner;
raw `X`/`Y` moves do too, so there is a single motion engine for X and Y.

## 7. Streaming protocol and flow control

- Each `pt` line is answered `ok` when its point has entered PB, or
  `? <reason>` if refused.
- The host uses **character counting**: it keeps the total length of sent but
  not yet answered lines below the RX buffer size (128 B with the build flag),
  so the board never has to discard input. At about 20 B per point, that is
  about 6 points in flight, and PB holds 64 more.
- Throughput needed: 25 mm/s with points 1 mm apart is 25 points/s ≈
  500 B/s, against ~11.5 kB/s for the serial link.

## 8. Things that limit accuracy, and how they are handled

- **Floats on AVR**: `double` is 32-bit `float`. Cumulative theta after 200
  turns (1 257 rad) still resolves to 1.2·10⁻⁴ rad, about 0.3 Y steps: fine.
  T and R are computed from theta and rho every point, never accumulated.
- **Ball speed near the centre** is capped by the arm motor's step rate
  (§5.3): at rho = 5 mm, 25 mm/s needs the arm at 286 °/s = 11 500 steps/s,
  so the ball slows there. This is physical, not a bug; raising the Y speed
  limit is the only cure.
- **Coupling sign** must be set (`couple + / -`) before jobs: without it, R
  ignores the arm and patterns smear radially.
- **Homing** first, so R = 0 means rho = rho_home.

## 9. Phases

Each phase ends with something testable on the table.

1. **Stepper core.** Timer1 ISR, step slices, step prep from single blocks
   ending at rest. `P` and raw X/Y moves use it. Test: step timing with the
   Saleae (steady rates, no gaps), and the existing commands behave as now.
2. **Planner and streaming.** Point buffer, segmenter, lookahead, `job`/`pt`/
   `end`, character-counting in the web player. Test: Farris at 25 mm/s,
   smooth and about 1 minute; starvation by pausing the host.
3. **Job control.** `hold`/`resume`/`stop`, progress reports, rlimit at
   enqueue. Web player buttons switch to these.
4. **Generators on the board.** `libraries/sandgen` (written: the ten
   generators above, `genpts`, and the web presets using it) wired into the
   firmware's `gen` command; RAM trimmed as in §3.3. Test: the board's
   `examples/benchmark` output matches `genpts --check` (point counts,
   end points, checksums), and its time per point.
5. **More generators**, polar-native ones first (logarithmic spiral,
   superellipse, sunflower, Lissajous).
6. **Optional: play `.thr` from the SD slot** as another point source, for a
   table that runs with no PC at all.

## 10. Decisions wanted

1. **Defaults**: ball speed 25 mm/s and ball acceleration 100 mm/s² to start?
2. **Junction model**: per-motor jerk (proposed) or GRBL-style junction
   deviation?
3. **One engine for X/Y**: route `P`, `T`/`R` and raw X/Y moves through the
   planner (proposed), or keep the old engine for jogging?
4. **SD playback** (phase 6): wanted, or leave the table PC-driven?

Decided: the hardware is CERN-OHL-P-2.0 and the software MIT (see the
README), so GRBL's GPLv3 planner is reimplemented rather than reused.
