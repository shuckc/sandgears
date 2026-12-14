// sandgen generators: see sandgen.h. Each is written from the mathematical
// definition of its curve, with sizes as fractions of the drawing radius.
// SPDX-License-Identifier: MIT

#include "sandgen.h"

#include <math.h>
#include <string.h>

namespace sandgen {

static const float PI_F = 3.14159265358979f;
static const float TWO_PI_F = 6.28318530717959f;

static float rad(float deg) { return deg * (PI_F / 180.0f); }

// the angle a, moved by whole turns to within half a turn of prev
static float unwrapNear(float prev, float a) {
  float d = fmodf(a - prev, TWO_PI_F);
  if (d > PI_F) d -= TWO_PI_F;
  if (d <= -PI_F) d += TWO_PI_F;
  return prev + d;
}

static uint32_t gcd(uint32_t a, uint32_t b) {
  while (b) {
    uint32_t t = a % b;
    a = b;
    b = t;
  }
  return a ? a : 1;
}

// ---- CartesianAdapter ----

void CartesianAdapter::begin(CartesianSource *src, float max_chord) {
  src_ = src;
  max_chord_ = max_chord;
  k_ = n_ = 0;
  started_ = have_last_ = false;
  theta_ = 0;
}

bool CartesianAdapter::emit(float x, float y, PolarPoint &p) {
  // drop exact repeats (zero-length segments), keep everything else
  if (have_last_ && fabsf(x - last_x_) < 1e-5f && fabsf(y - last_y_) < 1e-5f) return false;
  float a = atan2f(y, x);
  theta_ = have_last_ ? unwrapNear(theta_, a) : a;
  last_x_ = x;
  last_y_ = y;
  have_last_ = true;
  p.theta = theta_;
  p.rho = sqrtf(x * x + y * y);
  return true;
}

bool CartesianAdapter::next(PolarPoint &p) {
  for (;;) {
    if (k_ < n_) {
      ++k_;
      float t = (float)k_ / n_;
      if (emit(x0_ + (x1_ - x0_) * t, y0_ + (y1_ - y0_) * t, p)) return true;
      continue;
    }
    float x, y;
    if (!src_->nextXY(x, y)) return false;
    if (!started_) {
      started_ = true;
      x1_ = x;
      y1_ = y;
      if (emit(x, y, p)) return true;
      continue;
    }
    x0_ = x1_;
    y0_ = y1_;
    x1_ = x;
    y1_ = y;
    float len = sqrtf((x1_ - x0_) * (x1_ - x0_) + (y1_ - y0_) * (y1_ - y0_));
    float pieces = ceilf(len / max_chord_);
    n_ = pieces < 1 ? 1 : (pieces > 60000 ? 60000 : (uint16_t)pieces);
    k_ = 0;
  }
}

// ---- Generator ----

void Generator::defaults() {
  for (uint8_t i = 0; i < paramCount(); i++) value[i] = param(i).def;
}

bool Generator::set(const char *key, float x) {
  for (uint8_t i = 0; i < paramCount(); i++) {
    const Param &p = param(i);
    if (strcmp(p.key, key) == 0) {
      value[i] = x < p.min ? p.min : (x > p.max ? p.max : x);
      return true;
    }
  }
  return false;
}

// One parameter table per generator. Labels are only for the web page, which
// gets them from the host build (genpts), so on the board they are empty
// strings: constant tables live in RAM on AVR.
#ifdef __AVR__
#define L(s) ""
#else
#define L(s) s
#endif
#define PARAMS(...)                                   \
  static const Param *table(uint8_t &n) {             \
    static const Param t[] = {__VA_ARGS__};           \
    n = sizeof(t) / sizeof(t[0]);                     \
    return t;                                         \
  }                                                   \
  uint8_t paramCount() const override {               \
    uint8_t n;                                        \
    table(n);                                         \
    return n;                                         \
  }                                                   \
  const Param &param(uint8_t i) const override {      \
    uint8_t n;                                        \
    return table(n)[i];                               \
  }

// ---- Farris curve: cartesian ----
// Frank Farris's "mystery curve", z(t) = e^(i p t) + e^(i q t)/2 + i e^(i s t)/3,
// over one period. With integer frequencies whose differences share a factor
// m, it has m-fold symmetry (1, 6, -14: five-fold). Scaled so that its
// largest possible radius, 1 + 1/2 + 1/3, lands at `size`.
class Farris : public CartesianGenerator {
 public:
  const char *key() const override { return "farris"; }
  const char *name() const override { return "Farris curve"; }
  PARAMS({"p", L("Frequency p"), -20, 20, 1, 1}, {"q", L("Frequency q"), -20, 20, 6, 1},
         {"s", L("Frequency s"), -20, 20, -14, 1}, {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f},
         {"rotation", L("Rotation (degrees)"), -180, 180, 0, 1})
 protected:
  void start() override { i_ = 0; }
  bool nextXY(float &x, float &y) override {
    const uint16_t n = 1440;  // samples over the period; the adapter adds more where needed
    if (i_ > n) return false;
    float t = TWO_PI_F * i_ / n, k = v(3) * 6.0f / 11.0f, r = rad(v(4));
    float x0 = cosf(v(0) * t) + cosf(v(1) * t) / 2 - sinf(v(2) * t) / 3;
    float y0 = sinf(v(0) * t) + sinf(v(1) * t) / 2 + cosf(v(2) * t) / 3;
    x = k * (x0 * cosf(r) - y0 * sinf(r));
    y = k * (x0 * sinf(r) + y0 * cosf(r));
    i_++;
    return true;
  }

 private:
  uint16_t i_ = 0;
};

// ---- Wiggly spiral: polar ----
// An Archimedean spiral from `start` inwards by `pitch` per turn, its radius
// pulled in by up to twice `amplitude` by a sine with `wiggles` (whole)
// periods per turn, so the wiggles never pass the spiral: the outermost point
// is `start`. Sampled every `step` degrees until the spiral reaches `end`.
class WigglySpiral : public PolarGenerator {
 public:
  const char *key() const override { return "wigglyspiral"; }
  const char *name() const override { return "Wiggly spiral"; }
  PARAMS({"start", L("Start radius"), 0, 1, 1, 0.01f}, {"end", L("End radius"), 0, 1, 0, 0.01f},
         {"pitch", L("Pitch (radius per turn)"), 0.005f, 0.5f, 0.05f, 0.005f},
         {"amplitude", L("Wiggle amplitude"), 0, 0.2f, 0.02f, 0.005f},
         {"wiggles", L("Wiggles per turn"), 0, 60, 16, 1}, {"step", L("Step (degrees)"), 0.25f, 10, 1, 0.25f})
  void begin() override { i_ = 0; }
  bool next(PolarPoint &p) override {
    float theta = rad(v(5)) * i_;
    float sign = v(1) < v(0) ? -1.0f : 1.0f;  // inwards, or outwards if end > start
    float base = v(0) + sign * v(2) * theta / TWO_PI_F;
    if (i_ > 0 && (sign < 0 ? base < v(1) : base > v(1))) return false;
    float r = base - v(3) * (1 - sinf(floorf(v(4)) * theta));
    p.theta = theta;
    p.rho = r < 0 ? 0 : (r > 1 ? 1 : r);
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0;
};

// ---- Star spiral: cartesian (straight edges) ----
// A star with `points` tips whose size grows from 0 to `size` over `turns`
// turns: corners alternate between the outer radius and `depth` below it,
// half a point apart in angle, joined by straight edges. `twist` turns the
// star by that many degrees per turn as it grows.
class Star : public CartesianGenerator {
 public:
  const char *key() const override { return "star"; }
  const char *name() const override { return "Star"; }
  PARAMS({"points", L("Points"), 3, 16, 5, 1}, {"depth", L("Depth of the inner corners"), 0, 0.95f, 0.5f, 0.01f},
         {"turns", L("Turns"), 1, 60, 20, 1}, {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f},
         {"twist", L("Twist (degrees per turn)"), -45, 45, 0, 0.5f})
 protected:
  void start() override { i_ = 0; }
  bool nextXY(float &x, float &y) override {
    uint32_t per_turn = 2 * (uint32_t)v(0), n = per_turn * (uint32_t)v(2);
    if (i_ > n) return false;
    float f = (float)i_ / n, turns = f * v(2);
    float theta = TWO_PI_F * turns + rad(v(4)) * turns;
    float r = v(3) * f * ((i_ % 2) ? 1 - v(1) : 1);
    x = r * cosf(theta);
    y = r * sinf(theta);
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0;
};

// ---- Spokes: cartesian ----
// `spokes` radial spokes from `inner` to `outer`, each a sine wave of `waves`
// periods and `amplitude` sideways, drawn alternately outwards and inwards;
// each spoke joins the next with a straight move round the rim or the hub.
class Spokes : public CartesianGenerator {
 public:
  const char *key() const override { return "spokes"; }
  const char *name() const override { return "Spokes"; }
  PARAMS({"spokes", L("Spokes"), 2, 180, 48, 2}, {"waves", L("Waves per spoke"), 0, 12, 4, 0.5f},
         {"amplitude", L("Wave amplitude"), 0, 0.2f, 0.04f, 0.005f}, {"inner", L("Inner radius"), 0, 0.9f, 0, 0.01f},
         {"outer", L("Outer radius"), 0.1f, 1, 1, 0.01f})
 protected:
  void start() override {
    s_ = 0;
    j_ = 0;
  }
  bool nextXY(float &x, float &y) override {
    const uint16_t per = 120;  // samples along a spoke; the adapter adds more where needed
    if (s_ >= (uint16_t)v(0)) return false;
    float f = (float)j_ / per;
    if (s_ % 2) f = 1 - f;  // odd spokes run inwards
    float along = v(3) + (v(4) - v(3)) * f;
    float side = v(2) * sinf(TWO_PI_F * v(1) * f);
    float th = TWO_PI_F * s_ / v(0);
    x = along * cosf(th) - side * sinf(th);
    y = along * sinf(th) + side * cosf(th);
    if (++j_ > per) {
      j_ = 0;
      s_++;
    }
    return true;
  }

 private:
  uint16_t s_ = 0, j_ = 0;
};

// ---- Spiral band: polar ----
// A square wave drawn along an Archimedean spiral over `turns` turns: `teeth`
// per turn, each crossing a band `width` wide with a radial rung, then running
// along one edge of the band. The band's outer edge starts at `outer` and its
// inner edge ends at `inner`.
class SpiralBand : public PolarGenerator {
 public:
  const char *key() const override { return "spiralband"; }
  const char *name() const override { return "Spiral band"; }
  PARAMS({"outer", L("Outer edge"), 0.1f, 1, 1, 0.01f}, {"inner", L("Inner edge"), 0, 0.9f, 0.1f, 0.01f},
         {"turns", L("Turns"), 1, 40, 9, 1}, {"teeth", L("Teeth per turn"), 6, 240, 60, 1},
         {"width", L("Band width"), 0.005f, 0.2f, 0.05f, 0.005f})
  void begin() override { i_ = 0; }
  bool next(PolarPoint &p) override {
    // point i: tooth k = i / 2, at the tooth's angle; the two points of a
    // tooth are the rung's ends, in alternating order, so the path runs along
    // one edge, crosses, runs along the other edge, crosses back
    uint32_t teeth = (uint32_t)(v(2) * v(3)), k = i_ / 2;
    if (k > teeth) return false;
    float f = (float)k / teeth;
    float half = v(4) / 2, c0 = v(0) - half, c1 = v(1) + half;
    float centre = c0 + (c1 - c0) * f;
    bool first = (i_ % 2) == 0, outerFirst = (k % 2) == 0;
    bool outer = first ? outerFirst : !outerFirst;
    float r = centre + (outer ? half : -half);
    p.theta = TWO_PI_F * v(2) * f;
    p.rho = r < 0 ? 0 : (r > 1 ? 1 : r);
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0;
};

// ---- Polygon spiral: cartesian (straight sides) ----
// An Archimedean spiral from `start` to `end` over `turns` turns, made of
// straight sides, `sides` per turn; `twist` turns it by that many degrees per
// turn. With many sides it is a smooth spiral.
class PolygonSpiral : public CartesianGenerator {
 public:
  const char *key() const override { return "spiral"; }
  const char *name() const override { return "Polygon spiral"; }
  PARAMS({"sides", L("Sides per turn"), 3, 72, 12, 1}, {"turns", L("Turns"), 1, 60, 20, 1},
         {"start", L("Start radius"), 0, 1, 0, 0.01f}, {"end", L("End radius"), 0, 1, 1, 0.01f},
         {"twist", L("Twist (degrees per turn)"), -45, 45, 0, 0.5f})
 protected:
  void start() override { i_ = 0; }
  bool nextXY(float &x, float &y) override {
    uint32_t n = (uint32_t)v(0) * (uint32_t)v(1);
    if (i_ > n) return false;
    float f = (float)i_ / n, turns = f * v(1);
    float theta = TWO_PI_F * turns + rad(v(4)) * turns, r = v(2) + (v(3) - v(2)) * f;
    x = r * cosf(theta);
    y = r * sinf(theta);
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0;
};

// ---- Heart spiral: cartesian ----
// The heart curve x = 16 sin^3 t, y = 13 cos t - 5 cos 2t - 2 cos 3t - cos 4t,
// centred and drawn `hearts` times round while its size shrinks steadily from
// `size` to `inner`, so the hearts nest into one continuous line; `twist`
// turns each heart by that many degrees more than the last.
class Heart : public CartesianGenerator {
 public:
  const char *key() const override { return "heart"; }
  const char *name() const override { return "Heart spiral"; }
  PARAMS({"hearts", L("Hearts"), 1, 80, 24, 1}, {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f},
         {"inner", L("Innermost size"), 0, 1, 0.05f, 0.01f}, {"twist", L("Twist (degrees per heart)"), -30, 30, 0, 0.5f})
 protected:
  // the curve spans x -16..16 and y -17..11.92; shifted up by 0.084 its
  // farthest point from the centre is 16.925 away (computed numerically), so
  // this centres it and scales that point to 1
  static float hx(float t) {
    float s = sinf(t);
    return 16 * s * s * s / 16.925f;
  }
  static float hy(float t) {
    return (13 * cosf(t) - 5 * cosf(2 * t) - 2 * cosf(3 * t) - cosf(4 * t) + 0.084f) / 16.925f;
  }
  void start() override { i_ = 0; }
  bool nextXY(float &x, float &y) override {
    const uint16_t per = 180;  // samples per heart; the adapter adds more where needed
    uint32_t n = per * (uint32_t)v(0);
    if (i_ > n) return false;
    float f = (float)i_ / n, t = TWO_PI_F * i_ / per;
    float k = v(1) + (v(2) - v(1)) * f, a = rad(v(3)) * v(0) * f;
    float x0 = k * hx(t), y0 = k * hy(t);
    x = x0 * cosf(a) - y0 * sinf(a);
    y = x0 * sinf(a) + y0 * cosf(a);
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0;
};

// ---- Fermat's spiral: polar ----
// r = c * theta^power (power 0.5: Fermat's spiral; 1: Archimedean), both arms:
// in along one from the edge to the centre, out along the other (theta + pi).
// c puts the end of `turns` turns at `size`.
class FermatSpiral : public PolarGenerator {
 public:
  const char *key() const override { return "fermat"; }
  const char *name() const override { return "Fermat's spiral"; }
  PARAMS({"turns", L("Turns per arm"), 1, 30, 6, 1}, {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f},
         {"power", L("Power (0.5 Fermat, 1 Archimedes)"), 0.25f, 1.5f, 0.5f, 0.05f},
         {"step", L("Step (degrees)"), 0.5f, 10, 2, 0.5f})
  void begin() override {
    i_ = 0;
    tmax_ = TWO_PI_F * v(0);
    n_ = (uint32_t)ceilf(v(0) * 360.0f / v(3));
    c_ = v(1) / powf(tmax_, v(2));
  }
  bool next(PolarPoint &p) override {
    if (i_ > 2 * n_ + 1) return false;
    if (i_ <= n_) {  // in along the first arm
      float t = tmax_ * (n_ - i_) / n_;
      p.theta = t;
      p.rho = t > 0 ? c_ * powf(t, v(2)) : 0;
    } else {  // out along the second
      float t = tmax_ * (i_ - n_ - 1) / n_;
      p.theta = t + PI_F;
      p.rho = t > 0 ? c_ * powf(t, v(2)) : 0;
    }
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0, n_ = 1;
  float tmax_ = 1, c_ = 1;
};

// ---- Spirograph (cycloid family): cartesian ----
// A wheel of `wheel` teeth rolling inside (hypotrochoid) or outside
// (epitrochoid) a ring of `ring` teeth, the pen `pen` of the wheel's radius
// from its centre, over the full period (wheel / gcd(ring, wheel) turns).
// Scaled so its farthest possible point lands at `size`.
class Spirograph : public CartesianGenerator {
 public:
  const char *key() const override { return "spirograph"; }
  const char *name() const override { return "Spirograph"; }
  PARAMS({"ring", L("Ring teeth"), 10, 200, 96, 1}, {"wheel", L("Wheel teeth"), 5, 199, 63, 1},
         {"pen", L("Pen (fraction of the wheel)"), 0, 1.5f, 0.8f, 0.01f}, {"outside", L("Roll outside (0/1)"), 0, 1, 0, 1},
         {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f})
 protected:
  void start() override {
    uint32_t R = (uint32_t)v(0), r = (uint32_t)v(1);
    turns_ = r / gcd(R, r);
    i_ = 0;
  }
  bool nextXY(float &x, float &y) override {
    const uint16_t per = 360;  // samples per turn of the wheel's centre
    uint32_t n = per * turns_;
    if (i_ > n) return false;
    float R = v(0), r = v(1), d = v(2) * r, t = TWO_PI_F * i_ / per;
    float x0, y0, reach;
    if (v(3) < 0.5f) {  // inside: hypotrochoid
      x0 = (R - r) * cosf(t) + d * cosf((R - r) / r * t);
      y0 = (R - r) * sinf(t) - d * sinf((R - r) / r * t);
      reach = fabsf(R - r) + d;
    } else {  // outside: epitrochoid
      x0 = (R + r) * cosf(t) - d * cosf((R + r) / r * t);
      y0 = (R + r) * sinf(t) - d * sinf((R + r) / r * t);
      reach = R + r + d;
    }
    float k = v(4) / reach;
    x = k * x0;
    y = k * y0;
    i_++;
    return true;
  }

 private:
  uint32_t i_ = 0, turns_ = 1;
};

// ---- Rose (rhodonea), r = cos(n/d * t): polar ----
// Over d turns, every 0.5 degrees. Where cos is negative the point is on the
// opposite side (theta + pi); each crossing of the centre adds half a turn,
// so theta keeps increasing and the arm always swings the same way.
class Rose : public PolarGenerator {
 public:
  const char *key() const override { return "rose"; }
  const char *name() const override { return "Rose"; }
  PARAMS({"n", L("Petal numerator n"), 1, 20, 5, 1}, {"d", L("Denominator d"), 1, 10, 4, 1},
         {"size", L("Size (fraction of radius)"), 0.05f, 1, 1, 0.01f}, {"rotation", L("Rotation (degrees)"), -180, 180, 0, 1})
  void begin() override {
    s_ = 0;
    flip_ = 0;
    neg_ = false;
  }
  bool next(PolarPoint &p) override {
    uint32_t steps = 720 * (uint32_t)v(1);
    if (s_ > steps) return false;
    float t = TWO_PI_F * v(1) * s_ / steps;
    float r = v(2) * cosf(floorf(v(0)) / floorf(v(1)) * t);
    bool neg = r < 0;
    if (s_ > 0 && neg != neg_) flip_++;
    neg_ = neg;
    p.theta = t + flip_ * PI_F + rad(v(3));
    p.rho = neg ? -r : r;
    s_++;
    return true;
  }

 private:
  uint32_t s_ = 0, flip_ = 0;
  bool neg_ = false;
};

// ---- Registry ----

static Farris farris;
static WigglySpiral wiggly;
static Star star;
static Spokes spokes;
static SpiralBand band;
static PolygonSpiral spiral;
static Heart heart;
static FermatSpiral fermat;
static Spirograph spirograph;
static Rose rose;

static Generator *const registry[] = {&farris, &wiggly, &star,   &spokes,     &band,
                                      &spiral, &heart,  &fermat, &spirograph, &rose};

uint8_t count() { return sizeof(registry) / sizeof(registry[0]); }
Generator *at(uint8_t i) { return i < count() ? registry[i] : nullptr; }
Generator *find(const char *key) {
  for (uint8_t i = 0; i < count(); i++)
    if (strcmp(registry[i]->key(), key) == 0) return registry[i];
  return nullptr;
}

}  // namespace sandgen
