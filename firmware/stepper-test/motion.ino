// Lookahead motion planner for X (radius) and Y (arm): see firmware/MOTION-PLAN.md.
// SPDX-License-Identifier: MIT
//
// Point sources (host "pt" lines, on-board generators, single polar moves)
//   -> point buffer -> segmenter (job transform, rlimit, split, coupling)
//   -> planner blocks (ball-speed limits, junctions, backward/forward passes)
//   -> step prep (10 ms constant-rate slices) -> Timer1 interrupt (Bresenham).
//
// Arduino concatenates this tab after the main one, so it can use the main
// tab's globals; the main tab only calls this tab's functions (taking plain
// types), never its globals.

#include <util/atomic.h>
#include <sandgen.h>

// ---- Settings (saved with the others in EEPROM) ----
float ballSpeed = 25;    // mm/s, ball speed at the sand
float ballAccel = 100;   // mm/s^2
float jerkSteps = 300;   // steps/s: the most any motor's speed may jump at a junction

const float SPLIT_DEG = 3.0f;   // longest piece: arm turn ...
const float SPLIT_MM = 1.5f;    // ... and ball travel
const float R_MIN_MM = 2.0f;    // ball length floor for rotations at the centre
const float SLICE_S = 0.010f;   // step-slice duration

// ---- Point buffer ----
// Holds pattern points before the job transform. A host "pt" is answered
// "ok" when it is admitted (at most PB_ADMIT queued); points beyond that,
// which the host's character-counting window allows a few of, wait for their
// "ok" until the queue drains. So the serial line is always read and "!"
// always gets through.
const uint8_t PB_SIZE = 72, PB_ADMIT = 64;
static float pbTheta[PB_SIZE], pbRho[PB_SIZE];
static uint8_t pbHead = 0, pbTail = 0, pbCount = 0, pbOwed = 0;

// ---- Planner blocks ----
const uint8_t BB_SIZE = 16;
struct Block {
  uint32_t sx, sy, n;      // step counts, Bresenham major count
  uint8_t dirs;            // bit 0: X negative, bit 1: Y negative
  float mm;                // ball path length
  float ux, uy;            // signed steps per mm of ball path
  float accel;             // mm/s^2 allowed in this block
  float nomSqr;            // (mm/s)^2 cruise limit
  float maxEntrySqr;       // (mm/s)^2 junction limit with the previous block
  float entrySqr;          // (mm/s)^2 planned entry speed
  uint32_t point;          // pattern point this block ends on
};
static Block bb[BB_SIZE];
static uint8_t bbTail = 0, bbCount = 0;
static int32_t plX = 0, plY = 0;  // motor target after the last queued block

static uint8_t bbIndex(uint8_t k) { return (bbTail + k) % BB_SIZE; }

// ---- Step slices, played by the interrupt ----
const uint8_t SB_SIZE = 8;  // power of two
static volatile uint16_t sbSteps[SB_SIZE], sbOcr[SB_SIZE];
static volatile uint8_t sbCs[SB_SIZE], sbStb[SB_SIZE];
static volatile uint8_t sbHead = 0, sbTail = 0;
static uint32_t stbSX[SB_SIZE], stbSY[SB_SIZE], stbN[SB_SIZE];  // copies of blocks being stepped
static uint8_t stbDirs[SB_SIZE], stbHead = 0;
static volatile bool stRunning = false;
static volatile int32_t stPosX = 0, stPosY = 0;

// interrupt state
static bool isrSeg = false;
static uint8_t isrStb = 0xFF;
static uint16_t isrLeft = 0;
static uint32_t isrSX, isrSY, isrN, isrCX, isrCY;
static int8_t isrDX = 1, isrDY = 1;

// Step pins, written directly for speed: X step = Sanguino 15 = PD7, Y step = 22 = PC6.
#define X_STEP_HIGH() (PORTD |= _BV(7))
#define X_STEP_LOW() (PORTD &= ~_BV(7))
#define Y_STEP_HIGH() (PORTC |= _BV(6))
#define Y_STEP_LOW() (PORTC &= ~_BV(6))

ISR(TIMER1_COMPA_vect) {
  if (!isrSeg) {
    uint8_t t = sbTail;
    if (t == sbHead) {  // nothing queued: stop
      TIMSK1 &= ~_BV(OCIE1A);
      stRunning = false;
      isrStb = 0xFF;
      return;
    }
    isrLeft = sbSteps[t];
    OCR1A = sbOcr[t];
    TCCR1B = _BV(WGM12) | sbCs[t];
    uint8_t s = sbStb[t];
    if (s != isrStb) {  // first slice of a new block
      isrStb = s;
      isrSX = stbSX[s];
      isrSY = stbSY[s];
      isrN = stbN[s];
      isrDX = (stbDirs[s] & 1) ? -1 : 1;
      isrDY = (stbDirs[s] & 2) ? -1 : 1;
      digitalWrite(axes[AX_X].dirPin, (isrDX > 0) != axes[AX_X].dirInvert ? HIGH : LOW);
      digitalWrite(axes[AX_Y].dirPin, (isrDY > 0) != axes[AX_Y].dirInvert ? HIGH : LOW);
      isrCX = isrCY = isrN >> 1;
    }
    isrSeg = true;
  }
  bool sx = false, sy = false;
  isrCX += isrSX;
  if (isrCX >= isrN) {
    isrCX -= isrN;
    X_STEP_HIGH();
    sx = true;
  }
  isrCY += isrSY;
  if (isrCY >= isrN) {
    isrCY -= isrN;
    Y_STEP_HIGH();
    sy = true;
  }
  if (sx || sy) {
    delayMicroseconds(2);  // A4988 minimum pulse is 1 us
    X_STEP_LOW();
    Y_STEP_LOW();
    if (sx) stPosX += isrDX;
    if (sy) stPosY += isrDY;
  }
  if (--isrLeft == 0) {
    sbTail = (sbTail + 1) & (SB_SIZE - 1);
    isrSeg = false;
  }
}

// Start the interrupt if slices are waiting and it is idle. Called every
// loop, so a slice queued just as the interrupt went idle is never stranded.
static void stWake() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    if (!stRunning && sbTail != sbHead) {
      stRunning = true;
      TCCR1A = 0;
      TCCR1B = _BV(WGM12) | _BV(CS11);
      OCR1A = 200;  // first slice loads 100 us from now
      TCNT1 = 0;
      TIFR1 = _BV(OCF1A);
      TIMSK1 |= _BV(OCIE1A);
    }
  }
}

static bool sbFull() { return ((sbHead + 1) & (SB_SIZE - 1)) == sbTail; }
static bool sbEmpty() { return sbHead == sbTail; }

static void sbPush(uint16_t steps, float rate, uint8_t stb) {
  if (rate < 4) rate = 4;
  if (rate > 20000) rate = 20000;
  float cycles = F_CPU / rate;
  uint8_t cs;
  uint16_t ocr;
  if (cycles <= 65535.0f * 8) {
    cs = _BV(CS11);  // /8: 0.5 us ticks
    ocr = (uint16_t)(cycles / 8) - 1;
  } else {
    cs = _BV(CS11) | _BV(CS10);  // /64: 4 us ticks
    float o = cycles / 64 - 1;
    ocr = o > 65535 ? 65535 : (uint16_t)o;
  }
  uint8_t h = sbHead;
  sbSteps[h] = steps;
  sbOcr[h] = ocr;
  sbCs[h] = cs;
  sbStb[h] = stb;
  __asm__ __volatile__("" ::: "memory");  // slice written before it is published
  sbHead = (h + 1) & (SB_SIZE - 1);
}

// ---- Planner ----

static float vNow = 0;            // mm/s at the end of the slices prepared so far
static bool prepHas = false;      // a block is being sliced (always bb[bbTail])
static uint32_t prepDone = 0;     // its major steps sliced so far
static float sRefMm = 0, vRef = 0;  // its acceleration starts from vRef at sRefMm
static uint8_t prepStb = 0;
static bool holdReq = false, held = false;

static float axisVmax(uint8_t i) { return axes[i].vmax; }
static float axisAccel(uint8_t i) { return axes[i].acc; }

// Plan every block not yet being executed (GRBL's two passes, reimplemented).
static void plRecalc() {
  if (bbCount == 0) return;
  uint8_t first = prepHas ? 1 : 0;
  // backward: the newest block ends at rest; each entry must brake to the next
  float next = 0;
  for (int8_t k = bbCount - 1; k >= first; k--) {
    Block &b = bb[bbIndex(k)];
    float e = next + 2 * b.accel * b.mm;
    if (e > b.maxEntrySqr) e = b.maxEntrySqr;
    b.entrySqr = e;
    next = e;
  }
  // forward: each entry must be reachable from where the motion is now
  float reach;
  if (prepHas) {
    Block &c = bb[bbTail];
    reach = vRef * vRef + 2 * c.accel * (c.mm - sRefMm);
  } else {
    reach = vNow * vNow;
  }
  for (uint8_t k = first; k < bbCount; k++) {
    Block &b = bb[bbIndex(k)];
    if (b.entrySqr > reach) b.entrySqr = reach;
    reach = b.entrySqr + 2 * b.accel * b.mm;
  }
}

// Queue a straight motor-space move of dx, dy steps covering mm of ball path.
static void plAdd(int32_t dx, int32_t dy, float mm, uint32_t point) {
  Block &b = bb[bbIndex(bbCount)];
  b.sx = labs(dx);
  b.sy = labs(dy);
  b.n = b.sx > b.sy ? b.sx : b.sy;
  b.dirs = (dx < 0 ? 1 : 0) | (dy < 0 ? 2 : 0);
  b.mm = mm;
  b.ux = dx / mm;
  b.uy = dy / mm;
  b.point = point;
  float vnom = ballSpeed, acc = ballAccel;
  float kx = fabsf(b.ux), ky = fabsf(b.uy);
  if (kx > 0) {
    if (axisVmax(AX_X) / kx < vnom) vnom = axisVmax(AX_X) / kx;
    if (axisAccel(AX_X) / kx < acc) acc = axisAccel(AX_X) / kx;
  }
  if (ky > 0) {
    if (axisVmax(AX_Y) / ky < vnom) vnom = axisVmax(AX_Y) / ky;
    if (axisAccel(AX_Y) / ky < acc) acc = axisAccel(AX_Y) / ky;
  }
  b.nomSqr = vnom * vnom;
  b.accel = acc;
  // junction with the block before it, if that is still queued or being stepped
  float vj = 0;
  if (bbCount > 0) {
    Block &p = bb[bbIndex(bbCount - 1)];
    vj = vnom;
    float jx = fabsf(b.ux - p.ux), jy = fabsf(b.uy - p.uy);
    if (jx > 1e-6f && jerkSteps / jx < vj) vj = jerkSteps / jx;
    if (jy > 1e-6f && jerkSteps / jy < vj) vj = jerkSteps / jy;
    float pv = sqrtf(p.nomSqr);
    if (pv < vj) vj = pv;
  }
  b.maxEntrySqr = vj * vj;
  b.entrySqr = 0;
  bbCount++;
  plRecalc();
}

// Speed after s mm of the current block, from the trapezoid's three limits.
// (floats, not a Block: Arduino's generated prototypes come before the struct)
static float prepProfile(float accel, float mm, float nomSqr, float exitSqr, float s) {
  float acc = vRef * vRef + 2 * accel * (s - sRefMm);
  float dec = exitSqr + 2 * accel * (mm - s);
  float m = acc < dec ? acc : dec;
  if (nomSqr < m) m = nomSqr;
  return m > 0 ? sqrtf(m) : 0;
}

// Cut planned blocks into 10 ms slices until the slice buffer is full.
static void prepFill() {
  while (!sbFull() && !held) {
    if (!prepHas) {
      if (bbCount == 0) return;
      Block &b = bb[bbTail];
      prepStb = stbHead;
      stbHead = (stbHead + 1) & (SB_SIZE - 1);
      stbSX[prepStb] = b.sx;
      stbSY[prepStb] = b.sy;
      stbN[prepStb] = b.n;
      stbDirs[prepStb] = b.dirs;
      prepHas = true;
      prepDone = 0;
      sRefMm = 0;
      vRef = vNow;  // the speed the motion actually has now
      jobAtPoint(b.point);
    }
    Block &b = bb[bbTail];
    float mmps = b.mm / b.n;  // ball mm per major step
    float vmin = sqrtf(b.accel * mmps);
    uint32_t left = b.n - prepDone;
    float s = prepDone * mmps;
    uint32_t n;
    float v;
    if (holdReq) {  // decelerate along the path to rest
      float vEnd = vNow - b.accel * SLICE_S;
      if (vEnd <= vmin) {
        held = true;
        vNow = 0;
        return;
      }
      v = (vNow + vEnd) / 2;
      float nf = v * SLICE_S / mmps;
      n = nf < 1 ? 1 : (nf > left ? left : (uint32_t)(nf + 0.5f));
      float e = vNow * vNow - 2 * b.accel * n * mmps;
      vNow = e > 0 ? sqrtf(e) : 0;
    } else {
      float exitSqr = bbCount > 1 ? bb[bbIndex(1)].entrySqr : 0;
      float v0 = prepProfile(b.accel, b.mm, b.nomSqr, exitSqr, s);
      if (v0 < vmin) v0 = vmin;
      float nEst = v0 * SLICE_S / mmps;
      if (nEst < 1) nEst = 1;
      v = prepProfile(b.accel, b.mm, b.nomSqr, exitSqr, s + nEst * mmps / 2);
      if (v < vmin) v = vmin;
      float nf = v * SLICE_S / mmps;
      n = nf < 1 ? 1 : (nf > left ? left : (uint32_t)(nf + 0.5f));
      v = prepProfile(b.accel, b.mm, b.nomSqr, exitSqr, s + n * mmps / 2);
      if (v < vmin) v = vmin;
      vNow = prepProfile(b.accel, b.mm, b.nomSqr, exitSqr, s + n * mmps);
    }
    while (n > 0) {  // a slice holds at most 65535 steps
      uint16_t part = n > 60000 ? 60000 : (uint16_t)n;
      if (sbFull()) break;
      sbPush(part, v / mmps, prepStb);
      prepDone += part;
      n -= part;
    }
    if (prepDone >= b.n) {
      bbTail = (bbTail + 1) % BB_SIZE;
      bbCount--;
      prepHas = false;
    }
  }
}

// ---- Jobs: sources, segmenter, control ----

enum { JOB_NONE, JOB_STREAM, JOB_GEN, JOB_MOVE };
static uint8_t jobKind = JOB_NONE;
static bool jobEnd = false, jobFailed = false, jobStopping = false, jobDry = false;
static bool jobClick = false;      // interactive (click-to-move): refuse points when full
static bool jobIdleSaid = false;   // "job: idle" reported for the current rest
static float jobRmax = 100, jobRot = 0, jobSign = 1, jobOffsetDeg = 0, jobSpeed = 0;
static bool jobFirst = true;
static uint32_t jobPoints = 0, jobAt = 0, jobStartMs = 0;
static int32_t jobDryX = 0, jobDryY = 0;
static unsigned long jobReportMs = 0;
static sandgen::Generator *jobGen = nullptr;
static float savedBallSpeed = 0;
// the point segment being split into pieces
static float segDeg = 0, segMm = 0, segToDeg = 0, segToMm = 0;
static uint16_t segK = 0, segN = 0;
static int32_t segR = 0;
static uint32_t segPoint = 0;
static uint32_t underruns = 0;

bool motionBusy() { return jobKind != JOB_NONE || bbCount || prepHas || !sbEmpty() || stRunning; }
bool motionHeld() { return held; }

static void jobAtPoint(uint32_t p) { jobAt = p; }

static float machineDeg() { return polarT() / T_STEPS_PER_DEG; }
static float machineMm() { return rhoHome() + polarR() / R_STEPS_PER_MM; }

// Copy the interrupt's positions into the axes (status, rlimit guard, polar
// coordinates). Called every loop while the engine has work.
void motionSyncPos() {
  int32_t x, y;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    x = stPosX;
    y = stPosY;
  }
  axes[AX_X].pos = axes[AX_X].target = x;
  axes[AX_Y].pos = axes[AX_Y].target = y;
}

static void pbClear() {
  pbHead = pbTail = pbCount = pbOwed = 0;
}

static bool pbPush(float theta, float rho) {
  if (pbCount >= PB_SIZE) return false;
  pbTheta[pbHead] = theta;
  pbRho[pbHead] = rho;
  pbHead = (pbHead + 1) % PB_SIZE;
  pbCount++;
  return true;
}

// Begin a job from wherever the machine is.
static bool jobBegin(uint8_t kind) {
  if (motionBusy()) return err(F("motion busy; wait or stop first"));
  if (axes[AX_X].busy || axes[AX_X].homing || axes[AX_Y].busy || axes[AX_Y].homing)
    return err(F("X/Y busy; wait or stop first"));
  pbClear();
  bbTail = bbCount = 0;
  prepHas = held = holdReq = false;
  vNow = 0;
  jobKind = kind;
  jobEnd = jobFailed = jobStopping = false;
  jobFirst = true;
  jobIdleSaid = true;  // nothing to report until the first point arrives
  jobPoints = jobAt = 0;
  segK = segN = 0;
  segDeg = machineDeg();
  segMm = machineMm();
  segR = polarR();
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    stPosX = axes[AX_X].pos;
    stPosY = axes[AX_Y].pos;
  }
  plX = axes[AX_X].pos;
  plY = axes[AX_Y].pos;
  jobDryX = plX;
  jobDryY = plY;
  jobStartMs = millis();
  jobReportMs = 0;
  if (jobDry) {
    if (driversOn) setDrivers(false);
  } else if (!driversOn) {
    setDrivers(true);
  }
  if (jobSpeed > 0) {
    savedBallSpeed = ballSpeed;
    ballSpeed = jobSpeed;
  }
  return true;
}

static void jobError(const __FlashStringHelper *why) { jobErrorR(why, 0, 0, false); }
static void jobErrorR(const __FlashStringHelper *why, long a, long b, bool two) {
  if (jobFailed) return;
  jobFailed = true;
  jobEnd = true;
  pbClear();
  segK = segN = 0;
  jobGen = nullptr;
  Serial.print(F("job: error "));
  Serial.print(why);
  if (two) {
    Serial.print(' ');
    Serial.print(a);
    Serial.print(F(" > "));
    Serial.print(b);
  }
  Serial.println();
}

// Feed the planner: pieces of the current point segment, then the next point.
static void segmentFill() {
  while (bbCount < BB_SIZE && jobKind != JOB_NONE && !jobFailed && !jobStopping) {
    if (segK < segN) {
      segK++;
      float f = (float)segK / segN;
      float d = segDeg + (segToDeg - segDeg) * f, m = segMm + (segToMm - segMm) * f;
      float d0 = segDeg + (segToDeg - segDeg) * (segK - 1) / segN, m0 = segMm + (segToMm - segMm) * (segK - 1) / segN;
      int32_t T = lround(d * T_STEPS_PER_DEG);
      int32_t R = lround((m - rhoHome()) * R_STEPS_PER_MM);
      if (R > rLimit && R > segR) {
        jobErrorR(F("rlimit: R would reach"), R, rLimit, true);
        return;
      }
      segR = R;
      int32_t X = R + coupling(T) + rBase, Y = T;
      int32_t dx = X - plX, dy = Y - plY;
      if (dx || dy) {
        float drad = (d - d0) * (PI / 180.0f), dm = m - m0, mean = (m + m0) / 2;
        float L = sqrtf(dm * dm + mean * mean * drad * drad), Lr = fabsf(drad) * R_MIN_MM;
        plAdd(dx, dy, L > Lr ? L : Lr, segPoint);
        plX = X;
        plY = Y;
      }
      if (segK == segN) {
        segDeg = segToDeg;
        segMm = segToMm;
      }
      continue;
    }
    if (pbCount == 0) return;
    float th = pbTheta[pbTail], rho = pbRho[pbTail];
    pbTail = (pbTail + 1) % PB_SIZE;
    pbCount--;
    if (pbOwed && pbCount < PB_ADMIT) {  // a waiting point is admitted
      pbOwed--;
      Serial.println(F("ok"));
    }
    jobPoints++;
    float deg, mm;
    if (jobKind == JOB_MOVE) {  // machine coordinates already: degrees, mm
      deg = th;
      mm = rho;
    } else {
      if (rho < 0) rho = 0;
      if (rho > 1) rho = 1;
      deg = jobSign * th * (180.0f / PI) + jobRot;
      if (jobFirst) {  // the copy of the first point nearest the arm's angle
        jobOffsetDeg = 360.0f * lround((segDeg - deg) / 360.0f);
        jobFirst = false;
      }
      deg += jobOffsetDeg;
      mm = rho * jobRmax;
    }
    segToDeg = deg;
    segToMm = mm;
    float dd = fabsf(segToDeg - segDeg), dm = fabsf(segToMm - segMm);
    float approxL = dm + (segMm > segToMm ? segMm : segToMm) * dd * (PI / 180.0f);
    float pieces = ceilf(dd / SPLIT_DEG);
    float byLen = ceilf(approxL / SPLIT_MM);
    if (byLen > pieces) pieces = byLen;
    segN = pieces < 1 ? 1 : (pieces > 60000 ? 60000 : (uint16_t)pieces);
    segK = 0;
    segPoint = jobPoints;
  }
}

static void genFill() {
  while (jobGen && pbCount < PB_ADMIT && !jobFailed && !jobStopping) {
    sandgen::PolarPoint p;
    if (!jobGen->next(p)) {
      jobGen = nullptr;
      jobEnd = true;
      return;
    }
    pbPush(p.theta, p.rho);
  }
}

static void jobFinish(const __FlashStringHelper *msg) {
  uint8_t kind = jobKind;
  jobKind = JOB_NONE;
  jobGen = nullptr;
  motionSyncPos();
  if (jobDry) {  // nothing moved: put the counters back
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      stPosX = jobDryX;
      stPosY = jobDryY;
    }
    motionSyncPos();
    jobDry = false;
  }
  if (savedBallSpeed > 0) {
    ballSpeed = savedBallSpeed;
    savedBallSpeed = 0;
  }
  if (kind == JOB_MOVE) {
    Serial.print(msg);
    printPolar();
    Serial.println();
    return;
  }
  Serial.print(msg);
  Serial.print(jobPoints);
  Serial.print(F(" points "));
  Serial.print((millis() - jobStartMs) / 1000.0f, 1);
  Serial.println(F(" s"));
}

// Flush everything (used after a hold has brought the motion to rest, and by abort).
static void motionFlush() {
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    TIMSK1 &= ~_BV(OCIE1A);
    stRunning = false;
    sbHead = sbTail = 0;
    isrSeg = false;
    isrStb = 0xFF;
  }
  bbTail = bbCount = 0;
  prepHas = held = holdReq = false;
  vNow = 0;
  pbClear();
  segK = segN = 0;
}

// Called from the main loop.
void motionService() {
  if (jobKind == JOB_NONE && !motionBusy()) return;
  genFill();
  segmentFill();
  prepFill();
  stWake();
  if (jobKind != JOB_NONE || stRunning) motionSyncPos();

  bool drained = bbCount == 0 && !prepHas && sbEmpty() && !stRunning;
  // starved: the interrupt ran out of slices while there was still planned motion
  static bool wasStarved = false;
  bool starved = !stRunning && (bbCount || prepHas) && !held && !holdReq;
  if (starved && !wasStarved) underruns++;
  wasStarved = starved;

  if (jobStopping && (held || drained) && sbEmpty() && !stRunning) {
    motionFlush();
    Serial.print(F("job: stopped at point "));
    Serial.println(jobAt);
    jobFinish(F("job: ended after "));
    return;
  }
  if (jobKind != JOB_NONE && jobEnd && pbCount == 0 && segK >= segN && drained) {
    jobFinish(jobKind == JOB_MOVE ? F("done: ") : (jobFailed ? F("job: ended after ") : F("job: done ")));
    return;
  }
  // an open stream that has caught up and come to rest: say so once, with where it is
  bool atRest = jobKind == JOB_STREAM && !jobEnd && drained && pbCount == 0 && segK >= segN;
  if (atRest) {
    if (!jobIdleSaid) {
      jobIdleSaid = true;
      Serial.print(F("job: idle at point "));
      Serial.print(jobPoints);
      Serial.print(' ');
      printPolar();
      Serial.println();
    }
    return;  // no progress lines while waiting
  }
  if ((jobKind == JOB_STREAM || jobKind == JOB_GEN) && millis() - jobReportMs >= 200) {
    jobReportMs = millis();
    Serial.print(F("job: point "));
    Serial.print(jobAt);
    Serial.print(' ');
    printPolar();
    Serial.println(held ? F(" held") : F(""));
  }
}

// A click job resting at its last point with nothing queued is only waiting
// for more clicks: let any other command close it (as "end" would) rather than
// be refused as busy. Pattern streams are never closed this way.
bool motionReleaseIdleClick() {
  if (jobKind != JOB_STREAM || !jobClick || jobEnd || holdReq) return false;
  if (pbCount || segK < segN || bbCount || prepHas || !sbEmpty() || stRunning) return false;
  jobFinish(F("job: done "));
  return true;
}

// Immediate abort ("!", stopAll): no ramp; positions stay exactly as stepped.
void motionAbort() {
  if (!motionBusy()) return;
  motionFlush();
  motionSyncPos();
  if (jobKind != JOB_NONE) {
    Serial.print(F("job: aborted at point "));
    Serial.println(jobAt);
    jobFinish(jobKind == JOB_MOVE ? F("stopped polar move at ") : F("job: ended after "));
  }
}

// ---- Commands ----

// "key=value" job settings shared by job and gen; false if `tok` is not one.
static bool jobSetting(const char *tok) {
  const char *eq = strchr(tok, '=');
  if (!eq) return false;
  size_t k = eq - tok;
  float v = atof(eq + 1);
  if (k == 4 && !strncmp(tok, "rmax", 4)) jobRmax = v;
  else if (k == 3 && !strncmp(tok, "rot", 3)) jobRot = v;
  else if (k == 6 && !strncmp(tok, "mirror", 6)) jobSign = v != 0 ? -1 : 1;
  else if (k == 5 && !strncmp(tok, "speed", 5)) jobSpeed = v;
  else if (k == 3 && !strncmp(tok, "dry", 3)) jobDry = v != 0;
  else if (k == 5 && !strncmp(tok, "click", 5)) jobClick = v != 0;
  else return false;
  return true;
}

static void jobDefaults() {
  // full size: rho 1 lands one step inside rlimit
  jobRmax = rLimit == RLIMIT_OFF ? 100 : rhoHome() + (rLimit - 1) / R_STEPS_PER_MM;
  jobRot = 0;
  jobSign = 1;
  jobSpeed = 0;
  jobDry = false;
  jobClick = false;
}

// job rmax=<mm> rot=<deg> mirror=0|1 speed=<mm/s> dry=0|1
void cmdJob(char *rest) {
  jobDefaults();
  for (char *t = strtok(rest, " \t"); t; t = strtok(nullptr, " \t"))
    if (!jobSetting(t)) {
      err(F("usage: job rmax=<mm> rot=<deg> mirror=0|1 speed=<mm/s> dry=0|1 click=0|1"));
      return;
    }
  if (!jobBegin(JOB_STREAM)) return;
  Serial.println(F("job: started stream"));
}

// pt <theta> <rho>
void cmdPt(char *a, char *b) {
  if (jobKind != JOB_STREAM || jobEnd) {
    err(F("no streamed job (start one with job)"));
    return;
  }
  char *e1, *e2;
  float th = a ? strtod(a, &e1) : 0, rho = b ? strtod(b, &e2) : 0;
  if (!a || !b || *e1 || *e2) {
    err(F("usage: pt <theta> <rho>"));
    return;
  }
  if (jobClick && pbCount >= PB_ADMIT) {  // interactive: say no rather than queue it late
    Serial.println(F("? queue full"));
    return;
  }
  jobIdleSaid = false;
  if (!pbPush(th, rho)) {
    jobError(F("point buffer overflow: the host sent too far ahead"));
    return;
  }
  if (pbCount > PB_ADMIT) pbOwed++;
  else Serial.println(F("ok"));
}

void cmdEnd() {
  if (jobKind != JOB_STREAM) {
    err(F("no streamed job"));
    return;
  }
  jobEnd = true;
  Serial.println(F("ok"));
}

// gen <key> [param=value ...] [rmax=… rot=… mirror=… speed=… dry=…] | gen list | gen params <key>
void cmdGen(char *rest) {
  char *key = strtok(rest, " \t");
  if (!key || !strcmp(key, "list")) {
    for (uint8_t i = 0; i < sandgen::count(); i++) {
      Serial.print(sandgen::at(i)->key());
      Serial.print(sandgen::at(i)->polar() ? F(" polar") : F(" cartesian"));
      Serial.println();
    }
    return;
  }
  if (!strcmp(key, "params")) {
    char *k = strtok(nullptr, " \t");
    sandgen::Generator *g = k ? sandgen::find(k) : nullptr;
    if (!g) {
      err(F("usage: gen params <key>"));
      return;
    }
    for (uint8_t i = 0; i < g->paramCount(); i++) {
      const sandgen::Param &p = g->param(i);
      Serial.print(p.key);
      Serial.print(F(" min="));
      Serial.print(p.min, 3);
      Serial.print(F(" max="));
      Serial.print(p.max, 3);
      Serial.print(F(" default="));
      Serial.println(p.def, 3);
    }
    return;
  }
  sandgen::Generator *g = sandgen::find(key);
  if (!g) {
    err(F("no such generator (gen list)"));
    return;
  }
  g->defaults();
  jobDefaults();
  for (char *t = strtok(nullptr, " \t"); t; t = strtok(nullptr, " \t")) {
    if (jobSetting(t)) continue;
    char *eq = strchr(t, '=');
    if (!eq) {
      err(F("expected param=value"));
      return;
    }
    *eq = 0;
    if (!g->set(t, atof(eq + 1))) {
      err(F("no such parameter (gen params <key>)"));
      return;
    }
  }
  if (!jobBegin(JOB_GEN)) return;
  g->begin();
  jobGen = g;
  Serial.print(F("job: started gen "));
  Serial.println(key);
}

// A single coordinated polar move to absolute (deg, mm): the planner's P / T / R.
bool motionMove(float deg, float mm) { return motionMoveAt(deg, mm, 0); }

// ... at a given ball speed (mm/s; 0: the bspeed setting)
bool motionMoveAt(float deg, float mm, float speed) {
  jobDefaults();
  jobSpeed = speed;
  if (!jobBegin(JOB_MOVE)) return false;
  pbPush(deg, mm);
  jobEnd = true;
  return true;
}

void cmdHold() {
  if (!motionBusy()) {
    err(F("nothing moving"));
    return;
  }
  holdReq = true;
  Serial.println(F("job: holding"));
}

void cmdResume() {
  if (!holdReq) {
    err(F("not held"));
    return;
  }
  holdReq = false;
  held = false;
  vNow = 0;
  vRef = 0;
  if (prepHas) sRefMm = prepDone * (bb[bbTail].mm / bb[bbTail].n);
  plRecalc();
  Serial.println(F("job: resumed"));
}

// Planned stop: decelerate to rest along the path, then flush.
bool motionStop() {
  if (!motionBusy()) return false;
  holdReq = true;
  jobStopping = true;
  if (jobKind == JOB_NONE) jobKind = JOB_MOVE;  // so the finish is reported
  return true;
}

void motionStatus() {
  Serial.print(F("planner: "));
  Serial.print(jobKind == JOB_NONE ? F("idle") : jobKind == JOB_STREAM ? F("stream") : jobKind == JOB_GEN ? F("gen") : F("move"));
  if (held) Serial.print(F(" (held)"));
  else if (holdReq) Serial.print(F(" (holding)"));
  Serial.print(F(", points "));
  Serial.print(pbCount);
  Serial.print(F("/"));
  Serial.print(PB_ADMIT);
  Serial.print(F(", blocks "));
  Serial.print(bbCount);
  Serial.print(F("/"));
  Serial.print(BB_SIZE);
  Serial.print(F(", ball "));
  Serial.print(ballSpeed, 1);
  Serial.print(F(" mm/s, "));
  Serial.print(ballAccel, 0);
  Serial.print(F(" mm/s2, jerk "));
  Serial.print(jerkSteps, 0);
  Serial.print(F(" steps/s, underruns "));
  Serial.println(underruns);
}

// bspeed / baccel / jerk <value>; returns false if `cmd` is not one of them
bool cmdMotionSetting(const char *cmd, char *arg) {
  float *target;
  float lo, hi;
  if (!strcasecmp(cmd, "bspeed")) {
    target = &ballSpeed;
    lo = 1;
    hi = 500;
  } else if (!strcasecmp(cmd, "baccel")) {
    target = &ballAccel;
    lo = 1;
    hi = 5000;
  } else if (!strcasecmp(cmd, "jerk")) {
    target = &jerkSteps;
    lo = 0;
    hi = 20000;
  } else {
    return false;
  }
  if (arg) {
    char *e;
    float v = strtod(arg, &e);
    if (*e || v < lo || v > hi) {
      err(F("value out of range"));
      return true;
    }
    *target = v;
    saveSettings();
  }
  Serial.print(cmd);
  Serial.print(' ');
  Serial.println(*target, 1);
  return true;
}

float motionGetSetting(uint8_t i) { return i == 0 ? ballSpeed : (i == 1 ? ballAccel : jerkSteps); }
void motionSetSetting(uint8_t i, float v) {
  if (i == 0) ballSpeed = v;
  else if (i == 1) ballAccel = v;
  else jerkSteps = v;
}
