// "home all": home the radius and the arm angle from the one X homing switch.
// SPDX-License-Identifier: MIT
//
// The switch trips at a radius that varies once per arm turn (by about 160
// steps peak to peak): where the arm's ramp sits over the switch lever the
// homing disk is pushed straight down and trips early; elsewhere it first
// tilts to its limit and trips later. So:
//   1. home X as usual (a working radius reference);
//   2. at CAL_N arm angles round the turn, creep in from R = CAL_R_START until
//      the switch trips, stop, and creep back out past its release;
//   3. fit trip(theta) = a + b cos(theta) + c sin(theta) (and the same for the
//      release): the angle of the earliest trip becomes arm angle 0, and the
//      mean release radius becomes R = 0, independent of where the arm was;
//   4. move to P 0 0: the pattern centre (R = rcentre) at arm angle 0.
// Arduino puts this tab after the main one (and before motion.ino): it uses
// the main tab's globals and only motion.ino's functions.

const uint8_t CAL_N = 8;           // arm angles, equally spaced
const long CAL_R_START = 150;      // safe radius for turning the arm (steps)
const long CAL_R_DEEP = -400;      // give up if the switch has not tripped by here
const float CAL_SPEED = 3;         // mm/s while probing
const uint8_t CAL_CONFIRM = 20;    // consecutive polls that confirm a switch change

enum { CAL_IDLE, CAL_HOMING, CAL_TURN, CAL_IN, CAL_STOPPING, CAL_OUT, CAL_FINAL };
static uint8_t calState = CAL_IDLE;
static uint8_t calK = 0, calHits = 0;
static long calT0 = 0, calSeen = 0;
static bool calGot = false;
static long calTrip[CAL_N], calRel[CAL_N];

static long calT(uint8_t k) { return calT0 + (long)k * (long)(360.0f / CAL_N * T_STEPS_PER_DEG); }

static bool calGo(long t, long r, float speed) {
  return motionMoveAt(t / T_STEPS_PER_DEG, rhoHome() + r / R_STEPS_PER_MM, speed);
}

static void calFail(const __FlashStringHelper *why) {
  calState = CAL_IDLE;
  if (motionBusy()) motionStop();
  Serial.print(F("calib: FAILED: "));
  Serial.println(why);
}

void calCancel() {
  if (calState == CAL_IDLE) return;
  calState = CAL_IDLE;
  Serial.println(F("calib: cancelled"));
}

bool calActive() { return calState != CAL_IDLE; }

void calStart() {
  if (calState != CAL_IDLE) {
    err(F("calibration already running"));
    return;
  }
  if (couple == 0) {
    err(F("set the coupling sign first (couple + or couple -): the probes are polar moves"));
    return;
  }
  if (motionBusy() || axes[AX_X].busy || axes[AX_Y].busy || axes[AX_X].homing || axes[AX_Y].homing) {
    err(F("X/Y busy; wait or stop first"));
    return;
  }
  Serial.println(F("calib: homing X"));
  homeOutcomeX = 0;
  char x[] = "X";
  cmdHome(x, nullptr, nullptr);
  if (!axes[AX_X].homing) {
    calFail(F("could not start homing X"));
    return;
  }
  calState = CAL_HOMING;
}

// a, b, c of y = a + b cos t + c sin t over CAL_N equally spaced angles
static void calFit(const long *y, float &a, float &b, float &c, float &rms) {
  a = b = c = 0;
  for (uint8_t k = 0; k < CAL_N; k++) {
    float t = TWO_PI * k / CAL_N;
    a += y[k];
    b += y[k] * cos(t);
    c += y[k] * sin(t);
  }
  a /= CAL_N;
  b *= 2.0f / CAL_N;
  c *= 2.0f / CAL_N;
  rms = 0;
  for (uint8_t k = 0; k < CAL_N; k++) {
    float t = TWO_PI * k / CAL_N, e = y[k] - (a + b * cos(t) + c * sin(t));
    rms += e * e;
  }
  rms = sqrt(rms / CAL_N);
}

static void calApply() {
  float ta, tb, tc, trms, ra, rb, rc, rrms;
  calFit(calTrip, ta, tb, tc, trms);
  calFit(calRel, ra, rb, rc, rrms);
  float tAmp = sqrt(tb * tb + tc * tc), tPh = atan2(tc, tb) * 180.0f / PI;  // angle of the earliest trip
  if (tPh < 0) tPh += 360;
  Serial.print(F("calib: trip mean "));
  Serial.print(ta, 1);
  Serial.print(F(", amplitude "));
  Serial.print(tAmp, 1);
  Serial.print(F(", earliest at "));
  Serial.print(tPh, 1);
  Serial.print(F(" deg from the start, rms "));
  Serial.println(trms, 1);
  Serial.print(F("calib: release mean "));
  Serial.print(ra, 1);
  Serial.print(F(", amplitude "));
  Serial.print(sqrt(rb * rb + rc * rc), 1);
  Serial.print(F(", rms "));
  Serial.println(rrms, 1);

  // R = 0 at the mean release radius
  rBase += lround(ra);
  // arm angle 0 at the earliest trip, if the curve is clear enough to say
  if (tAmp >= 3 * trms && tAmp >= 20) {
    long shift = calT0 + lround(tPh * T_STEPS_PER_DEG);
    long r = polarR();
    axes[AX_Y].pos -= shift;
    axes[AX_Y].target = axes[AX_Y].pos;
    rBase = axes[AX_X].pos - coupling(axes[AX_Y].pos) - r;  // keep R through the change of T
    Serial.println(F("calib: arm angle 0 is now where the switch trips earliest"));
  } else {
    Serial.println(F("calib: the trip curve is too flat or noisy to fix the arm angle; T left as it was"));
  }
  Serial.println(F("calib: R 0 is now the mean release radius"));
  printPolar();
  Serial.println();
}

void calService() {
  if (calState == CAL_IDLE) return;
  switch (calState) {
    case CAL_HOMING:
      if (axes[AX_X].homing) return;
      if (homeOutcomeX != 1) {
        calFail(F("homing X failed"));
        return;
      }
      calK = 0;
      calT0 = polarT();
      if (!calGo(calT(0), CAL_R_START, 0)) {
        calFail(F("could not move"));
        return;
      }
      calState = CAL_TURN;
      return;

    case CAL_TURN:  // at the probe angle, at the safe radius: creep inwards
      if (motionBusy()) return;
      if (!calGo(calT(calK), CAL_R_DEEP, CAL_SPEED)) {
        calFail(F("could not move"));
        return;
      }
      calHits = 0;
      calState = CAL_IN;
      return;

    case CAL_IN:  // stop at the trip
      if (switchTriggered(0)) {
        if (calHits == 0) {
          motionSyncPos();
          calSeen = polarR();
        }
        if (++calHits >= CAL_CONFIRM) {
          calTrip[calK] = calSeen;
          motionStop();
          calState = CAL_STOPPING;
        }
      } else {
        calHits = 0;
      }
      if (calState == CAL_IN && !motionBusy()) calFail(F("the switch did not trip before R reached the limit"));
      return;

    case CAL_STOPPING:  // creep back out past the release
      if (motionBusy()) return;
      if (!calGo(calT(calK), CAL_R_START, CAL_SPEED)) {
        calFail(F("could not move"));
        return;
      }
      calHits = 0;
      calGot = false;
      calState = CAL_OUT;
      return;

    case CAL_OUT:
      if (!calGot) {
        if (!switchTriggered(0)) {
          if (calHits == 0) {
            motionSyncPos();
            calSeen = polarR();
          }
          if (++calHits >= CAL_CONFIRM) {
            calRel[calK] = calSeen;
            calGot = true;
          }
        } else {
          calHits = 0;
        }
      }
      if (motionBusy()) return;
      if (!calGot) {
        calFail(F("the switch did not release"));
        return;
      }
      Serial.print(F("calib: "));
      Serial.print(calK * 360.0f / CAL_N, 1);
      Serial.print(F(" deg: trip R="));
      Serial.print(calTrip[calK]);
      Serial.print(F(", release R="));
      Serial.println(calRel[calK]);
      if (++calK < CAL_N) {
        if (!calGo(calT(calK), CAL_R_START, 0)) {
          calFail(F("could not move"));
          return;
        }
        calState = CAL_TURN;
        return;
      }
      calApply();
      if (!calGo(0, rCentre, 0)) {  // P 0 0: the pattern centre, arm angle 0
        calFail(F("could not move to the centre"));
        return;
      }
      calState = CAL_FINAL;
      return;

    case CAL_FINAL:
      if (motionBusy()) return;
      calState = CAL_IDLE;
      homedAll = true;
      Serial.println(F("calib: done"));
      return;
  }
}
