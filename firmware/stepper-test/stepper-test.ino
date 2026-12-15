// Stepper and homing-switch test firmware for the sandgears controller:
// an Anet V1.0-style 3D printer board (ATmega1284P, 16 MHz, CH340 USB serial).
//
// Build/upload (MightyCore, urboot bootloader, over USB):
//   FQBN MightyCore:avr:1284:variant=modelP,clock=16MHz_external,BOD=4v3,
//        bootloader=uart0,pinout=sanguino,eeprom=keep,baudrate=default
// Serial: 115200 baud, newline-terminated commands, case-insensitive.
//
// Commands
//   X 200   X-200   X+200       move X relative (any of X Y Z E; several per
//   X=500                       line are fine: "X 200 Y -200")  / go to absolute
//   home X                      step X in the - direction until X's switch
//                               triggers (opens), then back until it closes
//                               again, and set X position to 0 there. Each
//                               phase gives up after hlimit steps. Homing is
//                               always -: use "invert" if - is the wrong way.
//   home E any                  ...using ANY switch (or name one: X/Y/Z)
//   home all                    home X, then probe the switch's trip radius at
//                               8 arm angles (calib.ino): arm angle 0 becomes
//                               the earliest-trip direction and R 0 the mean
//                               release radius, whatever the arm's angle was;
//                               ends at the pattern centre
//   hlimit X 8000 | hlimit all N  homing step limit (default 8000); "hlimit" lists
//   zero X | zero all           current position becomes 0 (target too)
//   speed X 1600 | speed all N  max speed, steps/s
//   accel X 3200 | accel all N  acceleration, steps/s^2
//   hspeed 400                  homing speed, steps/s (constant, no ramp)
//   invert X | invert all       reverse that axis's motor direction (toggles)
//   homeinvert X                toggle X's switch between normally-closed
//                               (default: triggered when HIGH) and
//                               normally-open (triggered when LOW)
//   on | off                    enable / disable (free-wheel) the drivers
//   stop  or  !                 stop everything at once (! works mid-line)
//   ?  or  status               positions, targets, speeds, switch states
//   defaults                    reset the saved settings (below) to defaults
//
// Saved in EEPROM whenever they change, and loaded at boot: invert,
// homeinvert, hlimit, couple, rlimit, speed, accel and hspeed. Positions are
// not saved.
//
// Polar (machine) coordinates, X = radius motor, Y = arm motor; see "Polar
// coordinates" below for the coupling between them:
//   T 900   R-200   T=14400 R=0 coordinated move of arm angle T (Y steps, 40
//                               per degree) and radius R (rack steps, 48.50
//                               per mm); X and Y move together on one ramp
//   P 90 50                     arm to 90 degrees, magnet to 50 mm (absolute)
//   couple + | - | off          sign of the X compensation (find it by test)
//   zero T | zero R             arm angle / radius here becomes 0
//   rlimit 5000 | rlimit 105mm | rlimit off
//                               max R, so the carriage can't run off the rack
//                               (default: rho 109 mm, the design reach). Moves
//                               ending beyond it are refused (unless they bring
//                               R back in), and anything that carries R past it
//                               mid-move stops at once. Only meaningful once X is
//                               homed and couple is set: with couple off, R
//                               ignores the arm, which still slides the carriage.
// Patterns, through the lookahead motion planner (motion.ino, see MOTION-PLAN.md):
//   job rmax=<mm> rot=<deg> mirror=0|1 speed=<mm/s> dry=0|1
//                               start a streamed pattern; then pt lines
//   pt <theta> <rho>            a point (radians, cumulative; 0..1); answered ok
//                               when queued. Keep the unanswered lines under the
//                               64-byte receive buffer (character counting).
//   end                         no more points: finish when the queue drains
//   gen <key> [param=value ...] [rmax=… rot=… mirror=… speed=… dry=…]
//                               a pattern generated on the board (gen list,
//                               gen params <key>)
//   hold | resume               decelerate to rest along the path / continue
//   stop                        planned stop: hold, then flush the queue
//   bspeed <mm/s> | baccel <mm/s2> | jerk <steps/s>
//                               ball speed, ball acceleration, and how much any
//                               motor's speed may jump at a corner (saved)
// dry=1 runs with the motor drivers off and restores the positions after.
//
// Unattended (play.ino; saved): autohome 1 runs home all at power-up, ending at
// P 0 0. playnext 1|2 makes a button on the E_T (extruder thermistor) input
// play the next preset when it opens (1, normally-closed button) or closes
// (2); next does the same from here. Presses while moving are ignored.
// P and T/R moves go through the planner too; raw X/Y moves and homing use
// the per-axis engine and are refused while the planner is busy.
//
// Build: arduino-cli compile --libraries firmware/libraries ... (needs sandgen).
//
// Homing X sets R = 0 at the homing point; the pattern centre (rho = 0) is
// rcentre steps further out (default 100), so patterns keep clear of the switch. Raw X/Y moves are
// refused while a polar move runs; Z and E are unaffected.
//
// Positions are in steps and start at 0 after every boot. Drivers enable
// automatically on any move and stay enabled (holding torque) until "off".
// X, Y and E share one enable line on this board, so they enable together.
// Ordinary moves ignore the switches; only "home" watches them.

#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stddef.h>
#include <EEPROM.h>

#if !defined(__AVR_ATmega1284P__)
#error Build for the ATmega1284P (MightyCore, Sanguino pinout).
#endif

// ---- Pins (Sanguino numbering, from Marlin's pins_ANET_10.h) ----
const uint8_t PIN_EN_XYE = 14;  // shared enable for X, Y, E (active low)
const uint8_t PIN_EN_Z = 26;    // Z enable (active low)
// The MOSFET outputs light the board's LEDs: D5 hot-end, D4 bed, D6 fan (found
// with "out"). Each also puts 12 V on its terminals. D1 is on chip pin 33, PA4
// (Sanguino 27), which also goes to the LCD connector (its pin 3).
const uint8_t PIN_HEATER_0 = 13;    // D5
const uint8_t PIN_HEATER_BED = 12;  // D4
const uint8_t PIN_FAN = 4;          // D6
const uint8_t PIN_LED_D1 = 27;      // D1 (PA4), also LCD connector pin 3

const uint8_t NUM_AXES = 4;
const uint8_t NUM_SWITCHES = 3;
const uint8_t SWITCH_PINS[NUM_SWITCHES] = {18, 19, 20};  // X, Y, Z endstops
const char SWITCH_NAMES[NUM_SWITCHES] = {'X', 'Y', 'Z'};
const int8_t SWITCH_ANY = -1;

// ---- Defaults ----
const float DEFAULT_SPEED = 1600;   // steps/s (1/2 rev/s at 1/16 microstepping)
const float DEFAULT_ACCEL = 3200;   // steps/s^2
const float DEFAULT_HSPEED = 400;   // homing steps/s
const long DEFAULT_HLIMIT = 8000;   // homing step limit per phase (X: ~165 mm of rack)

struct Axis {
  char name;
  uint8_t stepPin, dirPin, enPin;
  int8_t ownSwitch;        // index into SWITCH_PINS, or SWITCH_ANY if none

  long pos = 0, target = 0;
  float v = 0;             // current speed, steps/s; 0 = stopped
  float vmax = DEFAULT_SPEED, acc = DEFAULT_ACCEL;
  int8_t dir = 1;          // direction of current motion
  bool dirInvert = false;  // swap which DIR level means "+"
  unsigned long nextUs = 0;
  bool busy = false;       // a move is in progress; report when it ends

  bool homing = false;
  int8_t homeDir = 0, homeSwitch = SWITCH_ANY;
  long hlimit = DEFAULT_HLIMIT;  // homing gives up after this many steps (each phase)
  long homeLeft = 0, homeTaken = 0, homeLimit = 0;
  uint8_t homeHits = 0;
  uint8_t homePhase = 0;   // 0 seek the switch, 1 back off until it closes
  int8_t homeHit = 0;      // which switch triggered in phase 0
};

Axis axes[NUM_AXES];
float homingSpeed = DEFAULT_HSPEED;
bool driversOn = false;

// Polar state (see "Polar coordinates" below)
int8_t couple = 0;  // 0 off, +1 / -1: sign of the X compensation
long rBase = 0;     // X offset that makes R = 0 at the homed radius
const long RLIMIT_OFF = 0x7FFFFFFFL;
long rLimit = RLIMIT_OFF;  // max R (rack steps); set from defaults / EEPROM at boot
// The pattern centre (rho = 0) lies rCentre steps outside the homing point (where
// the switch closes again), so patterns never press the switch: it trips at
// slightly different radii at different arm angles. R is still counted from
// the homing point, so rlimit is unaffected.
const long DEFAULT_RCENTRE = 100;
long rCentre = DEFAULT_RCENTRE;
int8_t homeOutcomeX = 0;  // last X homing: 1 homed, -1 failed (for home all)
bool homedAll = false;     // home all has succeeded since power-up
bool autoHome = false;     // run home all at power-up (saved)

static void printPolar();
static void printRLimit();

// Switch state, debounced, for change reports
// true: normally-closed switch to ground, triggered (open) reads HIGH. The
// board's endstops are NC. false: normally-open, triggered reads LOW.
bool switchTrigHigh[NUM_SWITCHES] = {true, true, true};
bool switchReported[NUM_SWITCHES];
uint8_t switchStable[NUM_SWITCHES];

// ---- Hardware helpers ----

static void setOutput(uint8_t pin, uint8_t level) {
  digitalWrite(pin, level);
  pinMode(pin, OUTPUT);
}

// Every change is announced ("drivers on" / "drivers off ..."), including the
// automatic switch-on at the start of a move, so a client can track the state.
static void setDrivers(bool on) {
  bool changed = on != driversOn;
  digitalWrite(PIN_EN_XYE, on ? LOW : HIGH);
  digitalWrite(PIN_EN_Z, on ? LOW : HIGH);
  if (on && !driversOn) delay(2);  // let the drivers wake before stepping
  driversOn = on;
  if (changed)
    Serial.println(on ? F("drivers on") : F("drivers off (motors free; positions may no longer be true)"));
}

static bool switchRawHigh(uint8_t i) { return digitalRead(SWITCH_PINS[i]) == HIGH; }

// A broken or unplugged NC switch also reads HIGH, i.e. "triggered": fail-safe.
static bool switchTriggered(uint8_t i) { return switchRawHigh(i) == switchTrigHigh[i]; }

// which: a switch index, or SWITCH_ANY. Returns the triggered switch index, or -1.
static int8_t checkSwitch(int8_t which) {
  if (which != SWITCH_ANY) return switchTriggered(which) ? which : -1;
  for (uint8_t i = 0; i < NUM_SWITCHES; i++)
    if (switchTriggered(i)) return i;
  return -1;
}

static void setDir(Axis &a, int8_t d) {
  a.dir = d;
  digitalWrite(a.dirPin, (d > 0) != a.dirInvert ? HIGH : LOW);
  delayMicroseconds(2);  // A4988 direction setup time
}

static void pulse(Axis &a) {
  digitalWrite(a.stepPin, HIGH);
  delayMicroseconds(2);
  digitalWrite(a.stepPin, LOW);
  a.pos += a.dir;
}

// ---- Reporting ----

static void printAxisPos(const Axis &a) {
  Serial.print(a.name);
  Serial.print(F(" at "));
  Serial.println(a.pos);
}

static void printSwitch(uint8_t i) {
  Serial.print(SWITCH_NAMES[i]);
  Serial.print('=');
  Serial.print(switchTriggered(i) ? F("TRIGGERED") : F("open"));
  Serial.print(switchRawHigh(i) ? F("(H)") : F("(L)"));
}

static void printStatus() {
  Serial.println(F("axis      pos   target  speed/max   accel  hlimit  state"));
  for (Axis &a : axes) {
    char line[80];
    snprintf(line, sizeof(line), "  %c %9ld %9ld %5d/%-5d %6d %7ld  ", a.name, a.pos, a.target,
             (int)a.v, (int)a.vmax, (int)a.acc, a.hlimit);
    Serial.print(line);
    Serial.print(a.homing ? F("homing") : (a.busy ? F("moving") : F("idle")));
    Serial.println(a.dirInvert ? F(", dir inverted") : F(""));
  }
  Serial.print(F("switches: "));
  for (uint8_t i = 0; i < NUM_SWITCHES; i++) {
    printSwitch(i);
    Serial.print(switchTrigHigh[i] ? F(" NC   ") : F(" NO   "));
  }
  Serial.println();
  Serial.print(F("polar: "));
  printPolar();
  Serial.print(motionBusy() ? F(", moving") : F(""));
  Serial.print(F(", coupling "));
  Serial.print(couple > 0 ? F("+") : couple < 0 ? F("-") : F("off"));
  Serial.print(F(", rcentre "));
  Serial.print(rCentre);
  Serial.print(F(", "));
  printRLimit();
  Serial.println();
  Serial.print(F("drivers "));
  Serial.print(driversOn ? F("on") : F("off"));
  Serial.print(F(", homing speed "));
  Serial.println((int)homingSpeed);
  motionStatus();
  playStatus();
}

static void printHelp() {
  Serial.println(F("X 200 | X-200 | X=500 | home X [X|Y|Z|any] | home all | hlimit X|all N | zero X|all"));
  Serial.println(F("speed X|all N | accel X|all N | hspeed N"));
  Serial.println(F("invert X|all (motor direction) | homeinvert X|Y|Z (NC <-> NO switch)"));
  Serial.println(F("polar: T 900 | R-200 | T=14400 R=0 | P <deg> <mm> | couple +|-|off | zero T|R")); Serial.println(F("rlimit <steps> | <mm>mm | off (max R) | rcentre <steps> (pattern centre outside the homing point)"));
  Serial.println(F("job rmax=<mm> rot=<deg> mirror=0|1 speed=<mm/s> dry=0|1, then pt <theta> <rho> ... end"));
  Serial.println(F("gen <key> [param=value ...] [rmax= rot= mirror= speed= dry=] | gen list | gen params <key>"));
  Serial.println(F("hold | resume | bspeed <mm/s> | baccel <mm/s2> | jerk <steps/s>"));
  Serial.println(F("autohome 0|1 | playnext 0|1|2 (E_T button: off, opening, closing) | next"));
  Serial.println(F("on | off | stop | ! | ? | help | defaults (reset saved settings)"));
}

// ---- Motion ----

static float startSpeed(const Axis &a) {
  float vs = sqrtf(2.0f * a.acc);  // speed after one step from rest
  return vs < a.vmax ? vs : a.vmax;
}

static void stopAll(const __FlashStringHelper *why) {
  calCancel();
  motionAbort();
  for (Axis &a : axes) {
    if (a.busy || a.homing) {
      Serial.print(why);
      Serial.print(' ');
      printAxisPos(a);
    }
    a.target = a.pos;
    a.v = 0;
    a.homing = false;
    a.busy = false;
  }
}

static void homedX();

static void endHoming(Axis &a) {
  a.homing = false;
  a.busy = false;
  a.target = a.pos;
}

// Two phases:
//  0 seek:    step in the requested direction until the switch triggers
//             (an NC switch opens).
//  1 release: reverse, step until that same switch is no longer triggered
//             (closes again); that spot becomes position 0.
// Each phase is limited to the N steps given to "home". A phase change needs
// two consecutive reads, one step apart, to ignore contact bounce.
static void serviceHoming(Axis &a, unsigned long now) {
  if (a.homePhase == 0) {
    int8_t hit = checkSwitch(a.homeSwitch);
    a.homeHits = hit >= 0 ? a.homeHits + 1 : 0;
    if (a.homeHits >= 2) {
      a.homeHit = hit;
      a.homePhase = 1;
      a.homeHits = 0;
      a.homeLeft = a.homeLimit;
      Serial.print(a.name);
      Serial.print(F(" switch "));
      Serial.print(SWITCH_NAMES[hit]);
      Serial.print(F(" triggered after "));
      Serial.print(a.homeTaken);
      Serial.println(F(" steps; backing off until it closes"));
      a.homeTaken = 0;
      setDir(a, -a.dir);
    }
  } else {
    a.homeHits = switchTriggered(a.homeHit) ? 0 : a.homeHits + 1;
    if (a.homeHits >= 2) {
      endHoming(a);
      a.pos = a.target = 0;
      if (&a == &axes[0]) {
        homedX();   // X is the radius: R = 0 here, the homing point
        homeOutcomeX = 1;
      }
      Serial.print(a.name);
      Serial.print(F(" homed: switch "));
      Serial.print(SWITCH_NAMES[a.homeHit]);
      Serial.print(F(" closed again after "));
      Serial.print(a.homeTaken);
      Serial.println(F(" steps back; position set to 0"));
      return;
    }
  }
  if (a.homeLeft <= 0) {
    endHoming(a);
    if (&a == &axes[0]) homeOutcomeX = -1;
    Serial.print(a.name);
    Serial.print(a.homePhase == 0 ? F(" homing FAILED: no switch within ")
                                  : F(" homing FAILED: switch did not close again within "));
    Serial.print(a.homeTaken);
    Serial.print(F(" steps; "));
    printAxisPos(a);
    return;
  }
  pulse(a);
  a.homeLeft--;
  a.homeTaken++;
  a.nextUs += (unsigned long)(1e6f / homingSpeed);
  if ((long)(now - a.nextUs) > 100000L) a.nextUs = now;  // fell far behind
}

static void serviceAxis(Axis &a, unsigned long now) {
  if ((long)(now - a.nextUs) < 0) return;
  if (a.homing) {
    serviceHoming(a, now);
    return;
  }

  float vs = startSpeed(a);
  if (a.v == 0) {
    long delta = a.target - a.pos;
    if (delta == 0) {
      if (a.busy) {
        a.busy = false;
        Serial.print(F("done: "));
        printAxisPos(a);
      }
      return;
    }
    if (!driversOn) setDrivers(true);
    setDir(a, delta > 0 ? 1 : -1);
    a.v = vs;
    a.busy = true;
    a.nextUs = now;
  }

  // Moving in a.dir at speed a.v: take one step, then pick the next speed.
  pulse(a);
  long ahead = (a.target - a.pos) * a.dir;  // steps left this way; <= 0 means turn round
  float v2 = a.v * a.v;
  if (ahead <= 0 && a.v <= vs * 1.01f) {
    a.v = 0;                                 // stopped; restart (maybe reversed) next time
    a.nextUs += (unsigned long)(1e6f / vs);
    return;
  }
  float stopSteps = (v2 - vs * vs) / (2.0f * a.acc);
  if (ahead <= 0 || ahead <= stopSteps || a.v > a.vmax) {
    float nv2 = v2 - 2.0f * a.acc;           // decelerate
    a.v = nv2 > vs * vs ? sqrtf(nv2) : vs;
  } else if (a.v < a.vmax) {
    float nv = sqrtf(v2 + 2.0f * a.acc);     // accelerate
    a.v = nv < a.vmax ? nv : a.vmax;
  }
  a.nextUs += (unsigned long)(1e6f / a.v);
  if ((long)(now - a.nextUs) > 100000L) a.nextUs = now;
}

// Reports carry the position where the change began (its first poll), not
// where the debounce ended, so switch positions can be measured while moving.
static long switchAtT[NUM_SWITCHES], switchAtR[NUM_SWITCHES];
static void pollSwitches() {
  for (uint8_t i = 0; i < NUM_SWITCHES; i++) {
    bool t = switchTriggered(i);
    if (t == switchReported[i]) {
      switchStable[i] = 0;
    } else {
      if (switchStable[i] == 0) {
        // only when the planner owns X/Y: otherwise its counters are stale and
        // would overwrite the per-axis engine's positions (homing, jogs)
        if (motionBusy()) motionSyncPos();
        switchAtT[i] = polarT();
        switchAtR[i] = polarR();
      }
      if (++switchStable[i] >= 50) {  // ~50 consistent polls before reporting
        switchReported[i] = t;
        switchStable[i] = 0;
        Serial.print(F("switch "));
        printSwitch(i);
        Serial.print(F(" at T="));
        Serial.print(switchAtT[i]);
        Serial.print(F(" ("));
        Serial.print(stepsToDeg(switchAtT[i]), 2);
        Serial.print(F(" deg) R="));
        Serial.println(switchAtR[i]);
      }
    }
  }
}

// ---- Polar coordinates: arm angle T and magnet radius R ----
//
// X drives the centre pinion (lifted motor), Y the ring gear (driving motor).
// The rack is fixed to the arm, so the carriage only moves when the centre
// pinion turns relative to the arm. Turning the arm with X held still rolls
// the rack round the pinion and slides the carriage. To hold the radius, X
// must follow the arm: X += (g1/g2) * Y = 2/9 of each Y step, sign set by
// "couple" (it depends on motor and DIR polarity, so is found by test).
//
//   T = Y motor steps                   (arm angle; 40 steps per degree)
//   R = X - coupling(Y) - rBase         (rack steps; 48.50 steps per mm)
//
// T and R are always derived from the motor positions, so raw X/Y moves and
// polar moves stay consistent. Constants: config.scad's kinematics block.

const long MOTOR_STEPS = 200L * 16;            // full steps x microsteps per motor rev
const long G1_TEETH = 20, G2_TEETH = 90;       // driving pinion, ring gear
const long CP_TEETH = 14;                      // centre pinion
const float C_MOD = 1.5;                       // centre pinion / rack module
const float RHO_MAX = 109;                     // mm: design reach (config.scad rho_max), the default rlimit
const float RHO_HOME_CAD = 1.2;                // mm: radius of the homing point in the CAD model
                                               // (switch closes again: homing.scad rho_reset); sets the default rlimit
const float T_STEPS_PER_DEG = MOTOR_STEPS * (float)G2_TEETH / G1_TEETH / 360.0f;   // 40
const float R_STEPS_PER_MM = MOTOR_STEPS / (CP_TEETH * C_MOD * (float)M_PI);       // 48.50
static float rhoHome() { return -rCentre / R_STEPS_PER_MM; }  // rho (mm) at R = 0, the homing point
static float stepsToDeg(long t) { return t / T_STEPS_PER_DEG; }
const uint8_t AX_X = 0, AX_Y = 1;

static long roundDiv(long a, long b) { return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b); }

// X steps that undo the rack rolling round the pinion, with the arm at Y = t.
// Rounded from the absolute position, so the error never exceeds half a step.
static long coupling(long t) { return couple * roundDiv(G1_TEETH * t, G2_TEETH); }

static long polarT() { return axes[AX_Y].pos; }
static long polarR() { return axes[AX_X].pos - coupling(axes[AX_Y].pos) - rBase; }
static void setRZero() { rBase = axes[AX_X].pos - coupling(axes[AX_Y].pos); }

static void printPolar() {
  Serial.print(F("T="));
  Serial.print(polarT());
  Serial.print(F(" ("));
  Serial.print(polarT() / T_STEPS_PER_DEG, 2);
  Serial.print(F(" deg)  R="));
  Serial.print(polarR());
  Serial.print(F(" (rho "));
  Serial.print(rhoHome() + polarR() / R_STEPS_PER_MM, 2);
  Serial.print(F(" mm)"));
}

static bool polarBusy() {
  const Axis &x = axes[AX_X], &y = axes[AX_Y];
  return motionBusy() || x.busy || y.busy || x.homing || y.homing;
}

static void homedX() { setRZero(); }

// R limit. A move may end beyond rlimit only if it brings R back towards it
// (so you can always move back in after lowering the limit).
static bool rAllowed(long rEnd) {
  long rNow = polarR();
  if (rEnd <= rLimit || rEnd <= rNow) return true;
  Serial.print(F("? R would reach "));
  Serial.print(rEnd);
  Serial.print(F(", beyond rlimit "));
  Serial.print(rLimit);
  Serial.println(F("; move refused"));
  return false;
}

// Backstop while moving: R past the limit and still growing stops everything
// at once (abrupt, no ramp). Catches overshoot when raw X and Y run on their
// own ramps, where only the end points were checked.
static long lastR = 0;
static void stopAll(const __FlashStringHelper *why);
static void guardRLimit() {
  long r = polarR();
  bool moving = motionBusy() || axes[AX_X].busy || axes[AX_Y].busy || axes[AX_X].homing || axes[AX_Y].homing;
  if (moving && r > rLimit && r > lastR) {
    stopAll(F("rlimit reached, stopped"));
    Serial.print(F("R="));
    Serial.print(r);
    Serial.print(F(" > rlimit "));
    Serial.println(rLimit);
  }
  lastR = r;
}

static void printRLimit() {
  Serial.print(F("rlimit "));
  if (rLimit == RLIMIT_OFF) {
    Serial.print(F("off"));
    return;
  }
  Serial.print(rLimit);
  Serial.print(F(" (rho "));
  Serial.print(rhoHome() + rLimit / R_STEPS_PER_MM, 1);
  Serial.print(F(" mm)"));
}

static void polarGo(long t, long r) {
  if (!rAllowed(r)) return;
  motionMove(t / T_STEPS_PER_DEG, rhoHome() + r / R_STEPS_PER_MM);
  if (couple == 0) Serial.println(F("(coupling off: R is raw X; set it with couple + or couple -)"));
}

// ---- Settings kept in EEPROM ----
//
// Motor direction inversions, switch polarity (NC/NO), homing limits, rlimit,
// speeds, accelerations, homing speed and the coupling sign are saved
// whenever they change and loaded at boot. EEPROM
// survives power-off and firmware uploads (the urboot upload leaves it alone,
// and the fuses keep it across a chip erase). "defaults" resets them.

struct Settings {
  uint16_t magic;
  uint8_t version;
  uint8_t dirInvert;            // bit per axis
  uint8_t trigHigh;             // bit per switch: 1 = NC (triggered when HIGH)
  int8_t couple;
  long hlimit[NUM_AXES];
  long rlimit;
  uint16_t speed[NUM_AXES];     // max speed, steps/s
  uint16_t accel[NUM_AXES];     // steps/s^2
  uint16_t hspeed;              // homing steps/s
  float ball[3];                // planner: ball speed mm/s, ball accel mm/s^2, jerk steps/s
  int16_t rcentre;              // steps from the homing point out to the pattern centre
  uint8_t autohome;             // home all at power-up
  uint8_t playmode, playnext;   // play-next button: 0 off, 1 on opening, 2 on closing; next preset
  uint8_t check;                // sum of the bytes above
};
const uint16_t SETTINGS_MAGIC = 0x5347;  // "SG"
const uint8_t SETTINGS_VERSION = 6;  // 2: rlimit; 3: speed, accel, hspeed; 4: planner; 5: rcentre; 6: play
const int SETTINGS_ADDR = 0;

// (takes bytes, not a Settings&: Arduino's generated prototypes come before the struct)
static uint8_t settingsSum(const void *settings) {
  const uint8_t *p = (const uint8_t *)settings;
  uint8_t sum = 0;
  for (size_t k = 0; k < offsetof(Settings, check); k++) sum += p[k];
  return sum;
}

static void saveSettings() {
  Settings s;
  memset(&s, 0, sizeof(s));
  s.magic = SETTINGS_MAGIC;
  s.version = SETTINGS_VERSION;
  for (uint8_t i = 0; i < NUM_AXES; i++) {
    if (axes[i].dirInvert) s.dirInvert |= 1 << i;
    s.hlimit[i] = axes[i].hlimit;
    s.speed[i] = (uint16_t)axes[i].vmax;
    s.accel[i] = (uint16_t)axes[i].acc;
  }
  for (uint8_t i = 0; i < NUM_SWITCHES; i++)
    if (switchTrigHigh[i]) s.trigHigh |= 1 << i;
  s.couple = couple;
  s.rlimit = rLimit;
  s.hspeed = (uint16_t)homingSpeed;
  for (uint8_t i = 0; i < 3; i++) s.ball[i] = motionGetSetting(i);
  s.rcentre = (int16_t)rCentre;
  s.autohome = autoHome;
  s.playmode = playGetSetting(0);
  s.playnext = playGetSetting(1);
  s.check = settingsSum(&s);
  EEPROM.put(SETTINGS_ADDR, s);  // only rewrites bytes that changed
  Serial.println(F("(settings saved)"));
}

static void applyDefaults() {
  for (Axis &a : axes) {
    a.dirInvert = false;
    a.hlimit = DEFAULT_HLIMIT;
    a.vmax = DEFAULT_SPEED;
    a.acc = DEFAULT_ACCEL;
  }
  for (uint8_t i = 0; i < NUM_SWITCHES; i++) switchTrigHigh[i] = true;
  couple = 0;
  rBase = 0;
  rLimit = lround((RHO_MAX - RHO_HOME_CAD) * R_STEPS_PER_MM);  // physical reach, whatever rcentre is
  rCentre = DEFAULT_RCENTRE;
  autoHome = false;
  playSetSetting(0, 0);
  playSetSetting(1, 0);
  homingSpeed = DEFAULT_HSPEED;
  motionSetSetting(0, 25);
  motionSetSetting(1, 100);
  motionSetSetting(2, 300);
}

static void loadSettings() {
  Settings s;
  EEPROM.get(SETTINGS_ADDR, s);
  // Older versions are this layout cut short before a field: their checksum
  // byte sits where that field now starts. Keep their settings and add the
  // defaults for what they lack.
  bool migrated = false;
  if (s.magic == SETTINGS_MAGIC && s.version >= 3 && s.version <= 5) {
    size_t end = s.version == 3 ? offsetof(Settings, ball)
               : s.version == 4 ? offsetof(Settings, rcentre) : offsetof(Settings, autohome);
    const uint8_t *raw = (const uint8_t *)&s;
    uint8_t sum = 0;
    for (size_t k = 0; k < end; k++) sum += raw[k];
    if (raw[end] == sum) {
      if (s.version == 3) {
        s.ball[0] = 25;
        s.ball[1] = 100;
        s.ball[2] = 300;
      }
      if (s.version <= 4) s.rcentre = DEFAULT_RCENTRE;
      s.autohome = 0;
      s.playmode = 0;
      s.playnext = 0;
      s.version = SETTINGS_VERSION;
      s.check = settingsSum(&s);
      migrated = true;
    }
  }
  bool ok = s.magic == SETTINGS_MAGIC && s.version == SETTINGS_VERSION && s.check == settingsSum(&s);
  // Speeds of 0 would divide by zero in the motion code: treat as corrupt.
  if (ok && (s.hspeed < 1 || s.hspeed > 5000)) ok = false;
  if (ok && (s.rcentre < 0 || s.rcentre > 2000)) ok = false;
  if (ok && !(s.ball[0] >= 1 && s.ball[0] <= 500 && s.ball[1] >= 1 && s.ball[1] <= 5000 && s.ball[2] >= 0 && s.ball[2] <= 20000)) ok = false;
  for (uint8_t i = 0; ok && i < NUM_AXES; i++)
    if (s.speed[i] < 1 || s.speed[i] > 20000 || s.accel[i] < 1 || s.accel[i] > 20000) ok = false;
  if (!ok) {
    applyDefaults();
    Serial.println(F("no saved settings: using defaults"));
    return;
  }
  for (uint8_t i = 0; i < NUM_AXES; i++) {
    axes[i].dirInvert = s.dirInvert & (1 << i);
    axes[i].hlimit = s.hlimit[i];
    axes[i].vmax = s.speed[i];
    axes[i].acc = s.accel[i];
  }
  for (uint8_t i = 0; i < NUM_SWITCHES; i++) switchTrigHigh[i] = s.trigHigh & (1 << i);
  couple = s.couple;
  rLimit = s.rlimit;
  homingSpeed = s.hspeed;
  for (uint8_t i = 0; i < 3; i++) motionSetSetting(i, s.ball[i]);
  rCentre = s.rcentre;
  autoHome = s.autohome;
  playSetSetting(0, s.playmode);
  playSetSetting(1, s.playnext);
  Serial.println(F("settings loaded from EEPROM"));
  if (migrated) saveSettings();  // as version 4, with the planner defaults
}

// ---- Command parsing ----

static int8_t axisIndex(char c) {
  c = toupper((unsigned char)c);
  for (uint8_t i = 0; i < NUM_AXES; i++)
    if (axes[i].name == c) return i;
  return -1;
}

static int8_t switchIndex(const char *s) {
  if (!strcasecmp(s, "any")) return SWITCH_ANY;
  if (s[1] != '\0') return -2;
  char c = toupper((unsigned char)s[0]);
  for (uint8_t i = 0; i < NUM_SWITCHES; i++)
    if (SWITCH_NAMES[i] == c) return i;
  return -2;
}

static bool parseLong(const char *s, long &out) {
  if (!s || !*s) return false;
  char *end;
  out = strtol(s, &end, 10);
  return *end == '\0';
}

static bool err(const __FlashStringHelper *msg) {
  Serial.print(F("? "));
  Serial.println(msg);
  return false;
}

// "X" -> bit 0 ... "E" -> bit 3, "all" -> all bits; 0 (after an error message) if bad.
static uint8_t axisMask(const char *which) {
  if (!which) return err(F("which axis?")), 0;
  if (!strcasecmp(which, "all")) return (1 << NUM_AXES) - 1;
  int8_t i = which[1] == '\0' ? axisIndex(which[0]) : -1;
  if (i < 0) return err(F("axis must be X, Y, Z, E or all")), 0;
  return 1 << i;
}

// "home X [X|Y|Z|any]": always in the - direction, up to that axis's hlimit.
static void cmdHome(char *axisTok, char *switchTok, char *extraTok) {
  int8_t i = (axisTok && axisTok[1] == '\0') ? axisIndex(axisTok[0]) : -1;
  long dummy;
  if (i < 0 || extraTok) {
    err(F("usage: home X [X|Y|Z|any]  (always -; limit: hlimit X N; reverse: invert X)"));
    return;
  }
  if (switchTok && parseLong(switchTok, dummy)) {
    err(F("homing is always in the - direction; set the limit with hlimit X N"));
    return;
  }
  long n = -axes[i].hlimit;
  if (motionBusy() && (i == AX_X || i == AX_Y)) {
    err(F("X/Y busy with a polar move; stop first"));
    return;
  }
  Axis &a = axes[i];
  int8_t sw = a.ownSwitch;
  if (switchTok) {
    sw = switchIndex(switchTok);
    if (sw == -2) {
      err(F("switch must be X, Y, Z or any"));
      return;
    }
  }
  a.target = a.pos;
  a.v = 0;
  if (!driversOn) setDrivers(true);
  setDir(a, n > 0 ? 1 : -1);
  a.homing = true;
  a.busy = true;
  a.homeSwitch = sw;
  a.homeLimit = a.homeLeft = labs(n);
  a.homeTaken = 0;
  a.homeHits = 0;
  a.homePhase = 0;
  a.nextUs = micros();
  Serial.print(F("homing "));
  Serial.print(a.name);
  Serial.print(F(" -, up to "));
  Serial.print(labs(n));
  Serial.print(F(" steps, on switch "));
  if (sw == SWITCH_ANY) Serial.println(F("ANY"));
  else Serial.println(SWITCH_NAMES[sw]);
}

// "X 200", "X-200", "X+200", "X=500", "X = 500" ... repeated for several axes.
static bool cmdMoves(char *tok) {
  // Parse the whole line into new targets first; apply only if it all parses
  // and the radius it leads to is within rlimit.
  long target[NUM_AXES];
  for (uint8_t k = 0; k < NUM_AXES; k++) target[k] = axes[k].target;
  while (tok) {
    int8_t i = axisIndex(tok[0]);
    if (i < 0) return err(F("unknown command (try help)"));
    char *rest = tok + 1;
    if (*rest == '\0') rest = strtok(nullptr, " \t");
    if (!rest) return err(F("missing step count"));
    bool absolute = false;
    if (*rest == '=') {
      absolute = true;
      rest++;
      if (*rest == '\0') rest = strtok(nullptr, " \t");
    }
    long n;
    if (!parseLong(rest, n)) return err(F("bad step count"));
    Axis &a = axes[i];
    if (a.homing) return err(F("axis is homing; stop first"));
    if (motionBusy() && (i == AX_X || i == AX_Y)) return err(F("X/Y busy with the planner; stop first"));
    target[i] = absolute ? n : target[i] + n;
    tok = strtok(nullptr, " \t");
  }
  // X moves R directly; Y moves it through the coupling (the rack rolls).
  long rEnd = target[AX_X] - coupling(target[AX_Y]) - rBase;
  if ((target[AX_X] != axes[AX_X].target || target[AX_Y] != axes[AX_Y].target) && !rAllowed(rEnd))
    return false;
  for (uint8_t k = 0; k < NUM_AXES; k++) axes[k].target = target[k];
  return true;
}

// "T 900", "T-900", "T=14400", "R 200", "R=0" ... T and R together or alone.
// Relative values are from where the axes are now. One coordinated move.
static bool cmdPolar(char *tok) {
  if (polarBusy()) return err(F("X/Y busy; wait or stop first"));
  long t = polarT(), r = polarR();
  while (tok) {
    char which = toupper((unsigned char)tok[0]);
    if (which != 'T' && which != 'R') return err(F("polar moves take T and R only"));
    char *rest = tok + 1;
    if (*rest == '\0') rest = strtok(nullptr, " \t");
    if (!rest) return err(F("missing step count"));
    bool absolute = false;
    if (*rest == '=') {
      absolute = true;
      rest++;
      if (*rest == '\0') rest = strtok(nullptr, " \t");
    }
    long n;
    if (!parseLong(rest, n)) return err(F("bad step count"));
    long &v = which == 'T' ? t : r;
    v = absolute ? n : v + n;
    tok = strtok(nullptr, " \t");
  }
  polarGo(t, r);
  return true;
}

static bool parseFloat(const char *s, float &out) {
  if (!s || !*s) return false;
  char *end;
  out = strtod(s, &end);
  return *end == '\0';
}

// "P 90 50": arm to 90 degrees, magnet to 50 mm radius (absolute).
static void cmdP(char *degTok, char *mmTok) {
  float deg, mm;
  if (!parseFloat(degTok, deg) || !parseFloat(mmTok, mm)) {
    err(F("usage: P <degrees> <mm>"));
    return;
  }
  if (polarBusy()) {
    err(F("X/Y busy; wait or stop first"));
    return;
  }
  polarGo(lround(deg * T_STEPS_PER_DEG), lround((mm - rhoHome()) * R_STEPS_PER_MM));
}

// couple + | - | off. Keeps R where it is (only its meaning of X changes).
static void cmdCouple(char *tok) {
  if (tok) {
    int8_t c;
    if (!strcmp(tok, "+")) c = 1;
    else if (!strcmp(tok, "-")) c = -1;
    else if (!strcasecmp(tok, "off")) c = 0;
    else {
      err(F("usage: couple + | - | off"));
      return;
    }
    if (polarBusy()) {
      err(F("X/Y busy; wait or stop first"));
      return;
    }
    long r = polarR();
    bool changed = c != couple;
    couple = c;
    rBase = axes[AX_X].pos - coupling(axes[AX_Y].pos) - r;
    if (changed) saveSettings();
  }
  Serial.print(F("coupling "));
  Serial.println(couple > 0 ? F("+ (X += 2/9 of each Y step)")
                            : couple < 0 ? F("- (X -= 2/9 of each Y step)") : F("off"));
}

static void runCommand(char *line) {
  char copy[160];
  strncpy(copy, line, sizeof(copy) - 1);
  copy[sizeof(copy) - 1] = '\0';
  char *cmd = strtok(line, " \t");
  if (!cmd) return;
  // anything but the click stream's own traffic closes a resting click job first
  if (strcasecmp(cmd, "pt") && strcmp(cmd, "?") && strcasecmp(cmd, "status") && strcasecmp(cmd, "end") &&
      strcasecmp(cmd, "help"))
    motionReleaseIdleClick();
  // the rest of the line after the command word, untokenised (from the copy)
  char *rest = copy + (cmd - line) + strlen(cmd);
  char *a1 = strtok(nullptr, " \t");

  if (!strcasecmp(cmd, "pt")) {  // first: the hot path while a pattern streams
    cmdPt(a1, strtok(nullptr, " \t"));
  } else if (!strcasecmp(cmd, "job")) {
    cmdJob(rest);
  } else if (!strcasecmp(cmd, "end")) {
    cmdEnd();
  } else if (!strcasecmp(cmd, "gen")) {
    cmdGen(rest);
  } else if (!strcasecmp(cmd, "hold")) {
    cmdHold();
  } else if (!strcasecmp(cmd, "resume")) {
    cmdResume();
  } else if (cmdMotionSetting(cmd, a1)) {
    // bspeed / baccel / jerk
  } else if (!strcmp(cmd, "?") || !strcasecmp(cmd, "status")) {
    printStatus();
  } else if (!strcasecmp(cmd, "help")) {
    printHelp();
  } else if (!strcasecmp(cmd, "stop")) {
    calCancel();
    if (motionStop()) Serial.println(F("job: stopping"));  // planned: decelerate along the path
    else stopAll(F("stopped"));
  } else if (!strcasecmp(cmd, "on")) {
    if (driversOn) Serial.println(F("drivers on"));  // already on: still acknowledge
    else setDrivers(true);
  } else if (!strcasecmp(cmd, "off")) {
    stopAll(F("stopped"));
    if (!driversOn) Serial.println(F("drivers off"));
    else setDrivers(false);
  } else if (!strcasecmp(cmd, "home") && a1 && !strcasecmp(a1, "all")) {
    calStart();
  } else if (!strcasecmp(cmd, "home")) {
    char *a2 = strtok(nullptr, " \t");
    cmdHome(a1, a2, strtok(nullptr, " \t"));
  } else if (!strcasecmp(cmd, "zero") && a1 && (!strcasecmp(a1, "T") || !strcasecmp(a1, "R"))) {
    if (polarBusy()) {
      err(F("X/Y busy; wait or stop first"));
      return;
    }
    if (toupper((unsigned char)a1[0]) == 'R') {
      setRZero();
    } else {
      long r = polarR();  // arm angle becomes 0, radius stays put
      axes[AX_Y].pos = axes[AX_Y].target = 0;
      rBase = axes[AX_X].pos - coupling(0) - r;
    }
    printPolar();
    Serial.println();
  } else if (!strcasecmp(cmd, "couple")) {
    cmdCouple(a1);
  } else if (!strcasecmp(cmd, "P")) {
    cmdP(a1, strtok(nullptr, " \t"));
  } else if (!strcasecmp(cmd, "zero")) {
    if (motionBusy()) {
      err(F("planner busy; stop first"));
      return;
    }
    uint8_t mask = axisMask(a1);
    if (mask == (1 << NUM_AXES) - 1) rBase = 0;
    for (uint8_t i = 0; i < NUM_AXES; i++) {
      if (!(mask & (1 << i))) continue;
      Axis &a = axes[i];
      a.pos = a.target = 0;
      a.v = 0;
      a.busy = a.homing = false;
    }
    if (mask) Serial.println(F("zeroed"));
  } else if (!strcasecmp(cmd, "speed") || !strcasecmp(cmd, "accel")) {
    bool isSpeed = tolower(cmd[0]) == 's';
    uint8_t mask = axisMask(a1);
    long n;
    if (!mask) return;
    if (!parseLong(strtok(nullptr, " \t"), n) || n < 1 || n > 20000) {
      err(F("value must be 1..20000"));
      return;
    }
    for (uint8_t i = 0; i < NUM_AXES; i++) {
      if (!(mask & (1 << i))) continue;
      if (isSpeed) axes[i].vmax = n;
      else axes[i].acc = n;
    }
    Serial.println(F("ok"));
    saveSettings();
  } else if (!strcasecmp(cmd, "hspeed")) {
    long n;
    if (!parseLong(a1, n) || n < 1 || n > 5000) err(F("value must be 1..5000"));
    else {
      homingSpeed = n;
      Serial.println(F("ok"));
      saveSettings();
    }
  } else if (!strcasecmp(cmd, "invert") && motionBusy()) {
    err(F("planner busy; stop first"));
  } else if (!strcasecmp(cmd, "invert")) {
    uint8_t mask = axisMask(a1);
    for (uint8_t i = 0; i < NUM_AXES; i++)
      if ((mask & (1 << i)) && (axes[i].busy || axes[i].homing)) {
        err(F("axis is moving; stop first"));
        return;
      }
    for (uint8_t i = 0; i < NUM_AXES; i++) {
      if (!(mask & (1 << i))) continue;
      axes[i].dirInvert = !axes[i].dirInvert;
      Serial.print(axes[i].name);
      Serial.println(axes[i].dirInvert ? F(" direction inverted") : F(" direction normal"));
    }
    if (mask) saveSettings();
  } else if (!strcasecmp(cmd, "hlimit")) {
    if (!a1) {
      for (Axis &a : axes) {
        Serial.print(a.name);
        Serial.print(F(" hlimit "));
        Serial.println(a.hlimit);
      }
      return;
    }
    uint8_t mask = axisMask(a1);
    long n;
    if (!mask) return;
    if (!parseLong(strtok(nullptr, " \t"), n) || n < 1 || n > 1000000L) {
      err(F("usage: hlimit X|all N   (N steps, 1..1000000)"));
      return;
    }
    for (uint8_t i = 0; i < NUM_AXES; i++)
      if (mask & (1 << i)) axes[i].hlimit = n;
    Serial.println(F("ok"));
    saveSettings();
  } else if (!strcasecmp(cmd, "out")) {
    // The heater, bed and fan MOSFET outputs (and their indicator LEDs). Each
    // puts 12 V on its terminals: only with nothing heating connected.
    uint8_t pin = 0;
    if (a1 && !strcasecmp(a1, "heater")) pin = PIN_HEATER_0;
    else if (a1 && !strcasecmp(a1, "bed")) pin = PIN_HEATER_BED;
    else if (a1 && !strcasecmp(a1, "fan")) pin = PIN_FAN;
    else if (a1 && !strcasecmp(a1, "pb0")) pin = 0;  // PB0: E direction, and the bootloader's LED pin
    else if (a1 && !strcasecmp(a1, "d1")) pin = PIN_LED_D1;
    bool known = a1 && (!strcasecmp(a1, "heater") || !strcasecmp(a1, "bed") || !strcasecmp(a1, "fan") ||
                        !strcasecmp(a1, "pb0") || !strcasecmp(a1, "d1"));
    long v;
    if (!known || !parseLong(strtok(nullptr, " \t"), v) || v < 0 || v > 1) {
      err(F("usage: out heater|bed|fan|pb0|d1 0|1  (12 V on the heater/bed/fan terminals: nothing heating connected!)"));
      return;
    }
    pinMode(pin, OUTPUT);
    digitalWrite(pin, v ? HIGH : LOW);
    Serial.print(F("out "));
    Serial.print(a1);
    Serial.println(v ? F(" on") : F(" off"));
  } else if (!strcasecmp(cmd, "next")) {
    playPress();
  } else if (!strcasecmp(cmd, "autohome") || !strcasecmp(cmd, "playnext")) {
    bool isAuto = tolower(cmd[0]) == 'a';
    if (a1) {
      long n;
      if (!parseLong(a1, n) || n < 0 || n > (isAuto ? 1 : 2)) {
        err(isAuto ? F("usage: autohome 0|1") : F("usage: playnext 0|1|2  (off, on opening, on closing)"));
        return;
      }
      if (isAuto) autoHome = n;
      else playSetSetting(0, n);
      saveSettings();
    }
    playStatus();
  } else if (!strcasecmp(cmd, "rcentre")) {
    if (a1) {
      long n;
      if (!parseLong(a1, n) || n < 0 || n > 2000) {
        err(F("usage: rcentre <steps 0..2000>  (pattern centre this far outside the homing point)"));
        return;
      }
      if (motionBusy()) {
        err(F("planner busy; stop first"));
        return;
      }
      rCentre = n;
      saveSettings();
    }
    Serial.print(F("rcentre "));
    Serial.print(rCentre);
    Serial.print(F(" steps ("));
    Serial.print(rCentre / R_STEPS_PER_MM, 2);
    Serial.println(F(" mm outside the homing point)"));
  } else if (!strcasecmp(cmd, "rlimit")) {
    if (a1) {
      long n;
      size_t len = strlen(a1);
      if (!strcasecmp(a1, "off")) {
        n = RLIMIT_OFF;
      } else if (len > 2 && !strcasecmp(a1 + len - 2, "mm")) {
        a1[len - 2] = '\0';
        float mm;
        if (!parseFloat(a1, mm)) {
          err(F("usage: rlimit <steps> | <mm>mm | off"));
          return;
        }
        n = lround((mm - rhoHome()) * R_STEPS_PER_MM);
      } else if (!parseLong(a1, n)) {
        err(F("usage: rlimit <steps> | <mm>mm | off"));
        return;
      }
      rLimit = n;
      saveSettings();
    }
    printRLimit();
    Serial.println();
  } else if (!strcasecmp(cmd, "defaults")) {
    stopAll(F("stopped"));
    applyDefaults();
    for (uint8_t i = 0; i < NUM_SWITCHES; i++) switchReported[i] = switchTriggered(i);
    Serial.println(F("settings reset to defaults"));
    saveSettings();
  } else if (!strcasecmp(cmd, "homeinvert")) {
    int8_t s = a1 ? switchIndex(a1) : -2;
    if (s < 0) {
      err(F("usage: homeinvert X|Y|Z"));
    } else {
      switchTrigHigh[s] = !switchTrigHigh[s];
      switchReported[s] = switchTriggered(s);
      Serial.print(F("switch "));
      Serial.print(SWITCH_NAMES[s]);
      Serial.println(switchTrigHigh[s] ? F(" normally-closed: triggered when HIGH")
                                       : F(" normally-open: triggered when LOW"));
      saveSettings();
    }
  } else {
    // Not a word command: axis moves, parsed afresh from the untouched copy.
    char first = toupper((unsigned char)cmd[0]);
    if (first == 'T' || first == 'R') cmdPolar(strtok(copy, " \t"));
    else if (cmdMoves(strtok(copy, " \t"))) Serial.println(F("ok"));
  }
}

// ---- Setup / loop ----

static char lineBuf[160];  // gen lines with several parameters are long
static uint8_t lineLen = 0;
static bool lineOverflow = false;

static void pollSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '!') {
      stopAll(F("stopped"));
      continue;
    }
    if (c == '\n' || c == '\r') {
      if (lineOverflow) err(F("line too long"));
      else if (lineLen > 0) {
        lineBuf[lineLen] = '\0';
        runCommand(lineBuf);
      }
      lineLen = 0;
      lineOverflow = false;
    } else if (lineLen < sizeof(lineBuf) - 1) {
      lineBuf[lineLen++] = c;
    } else {
      lineOverflow = true;
    }
  }
}

void setup() {
  // Heaters and fan off before anything else.
  setOutput(PIN_HEATER_0, LOW);
  setOutput(PIN_HEATER_BED, LOW);
  setOutput(PIN_FAN, LOW);
  setOutput(PIN_EN_XYE, HIGH);
  setOutput(PIN_EN_Z, HIGH);

  //            name step dir enable       own switch
  const Axis defs[NUM_AXES] = {
      {'X', 15, 21, PIN_EN_XYE, 0},
      {'Y', 22, 23, PIN_EN_XYE, 1},
      {'Z', 3, 2, PIN_EN_Z, 2},
      {'E', 1, 0, PIN_EN_XYE, SWITCH_ANY},
  };
  for (uint8_t i = 0; i < NUM_AXES; i++) {
    axes[i] = defs[i];
    setOutput(axes[i].stepPin, LOW);
    setOutput(axes[i].dirPin, LOW);
  }
  Serial.begin(115200);
  Serial.println(F("sandgears stepper test ready. 'help' for commands."));
  loadSettings();

  for (uint8_t i = 0; i < NUM_SWITCHES; i++) {
    pinMode(SWITCH_PINS[i], INPUT_PULLUP);
    switchReported[i] = switchTriggered(i);
  }
  playInit();
  printStatus();
  if (autoHome) {
    Serial.println(F("autohome: home all"));
    calStart();
  }
}

void loop() {
  pollSerial();
  motionService();
  calService();
  playService();
  unsigned long now = micros();
  bool planning = motionBusy();
  for (uint8_t i = 0; i < NUM_AXES; i++)
    if (!(planning && (i == AX_X || i == AX_Y))) serviceAxis(axes[i], now);
  guardRLimit();
  pollSwitches();
}
