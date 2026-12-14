// sandgen: pattern generators for the sandgears table, as point sources.
// SPDX-License-Identifier: MIT
//
// Portable C++ (no Arduino, no heap, no STL), built both into the firmware
// and into the host tool genpts (firmware/tools/genpts.cpp), so the web
// page's preview and the table come from the same code. float throughout,
// because double is 32-bit float on AVR and the host must match.
//
// Every generator yields (theta, rho) points one at a time:
//   theta  radians, cumulative (keeps counting past 2*pi), 0 = +x,
//          anticlockwise positive
//   rho    0 at the centre, 1 at the edge of the drawing area
// Consecutive points are joined by the table with lines straight in
// (theta, rho), i.e. spiral segments.
//
// Two kinds:
//   PolarGenerator      shapes defined in polar emit points directly
//   CartesianGenerator  shapes defined in x/y (table radii) go through a
//                       CartesianAdapter, which subdivides each straight x/y
//                       chord so the table's spiral segments stay on it, and
//                       unwraps theta
//
// Sizes are fractions of the drawing radius, so a pattern keeps its
// proportions on any table; the job's max radius sets its real size.

#pragma once
#include <stdint.h>

namespace sandgen {

const uint8_t MAX_PARAMS = 8;

struct PolarPoint {
  float theta;
  float rho;
};

struct Param {
  const char *key;
  const char *label;
  float min, max, def, step;
};

class PointSource {
 public:
  virtual bool next(PolarPoint &p) = 0;  // false when there are no more points
};

class CartesianSource {
 public:
  virtual bool nextXY(float &x, float &y) = 0;  // x, y in table radii
};

class CartesianAdapter : public PointSource {
 public:
  // max_chord: longest straight piece, in table radii (0.01 = 1 mm on a
  // 100 mm drawing radius)
  void begin(CartesianSource *src, float max_chord = 0.01f);
  bool next(PolarPoint &p) override;

 private:
  bool emit(float x, float y, PolarPoint &p);
  CartesianSource *src_ = nullptr;
  float max_chord_ = 0.01f;
  float x0_ = 0, y0_ = 0, x1_ = 0, y1_ = 0;  // chord being subdivided
  uint16_t k_ = 0, n_ = 0;                   // pieces emitted, pieces in chord
  bool started_ = false, have_last_ = false;
  float last_x_ = 0, last_y_ = 0, theta_ = 0;
};

class Generator : public PointSource {
 public:
  virtual const char *key() const = 0;
  virtual const char *name() const = 0;
  virtual bool polar() const = 0;               // true: emits polar points directly
  virtual uint8_t paramCount() const = 0;
  virtual const Param &param(uint8_t i) const = 0;
  virtual void begin() = 0;                     // restart from the first point

  void defaults();                              // every parameter to its default
  bool set(const char *key, float v);           // clamped to min..max; false if no such key
  float value[MAX_PARAMS];

 protected:
  float v(uint8_t i) const { return value[i]; }
};

class PolarGenerator : public Generator {
 public:
  bool polar() const override { return true; }
};

class CartesianGenerator : public Generator, protected CartesianSource {
 public:
  bool polar() const override { return false; }
  void begin() override {
    start();
    adapter_.begin(this);
  }
  bool next(PolarPoint &p) override { return adapter_.next(p); }

 protected:
  virtual void start() = 0;  // reset the x/y sequence

 private:
  CartesianAdapter adapter_;
};

// Registry
uint8_t count();
Generator *at(uint8_t i);
Generator *find(const char *key);

}  // namespace sandgen
