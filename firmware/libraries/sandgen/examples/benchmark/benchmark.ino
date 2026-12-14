// SPDX-License-Identifier: MIT
// Runs every sandgen generator with its defaults on the board and reports
// point count, first/last point, a checksum (compare with `genpts --check`
// on the PC) and the time per point. 115200 baud.

#include <sandgen.h>

using namespace sandgen;

extern int __heap_start, *__brkval;
static int freeRam() {
  int v;
  return (int)&v - (__brkval == 0 ? (int)&__heap_start : (int)__brkval);
}

void setup() {
  Serial.begin(115200);
  Serial.println(F("sandgen benchmark"));
  Serial.print(F("free RAM: "));
  Serial.println(freeRam());
  for (uint8_t g = 0; g < count(); g++) {
    Generator *gen = at(g);
    gen->defaults();
    gen->begin();
    PolarPoint p, first = {0, 0};
    unsigned long n = 0, t0 = micros(), worst = 0, last = t0;
    double sum = 0;
    while (gen->next(p)) {
      unsigned long now = micros();
      if (n && now - last > worst) worst = now - last;
      last = now;
      if (!n) first = p;
      sum += p.theta + p.rho;
      n++;
    }
    unsigned long dt = micros() - t0;
    char buf[40];
    Serial.print(gen->key());
    Serial.print(F(" points="));
    Serial.print(n);
    Serial.print(F(" first="));
    Serial.print(dtostrf(first.theta, 1, 4, buf));
    Serial.print(',');
    Serial.print(dtostrf(first.rho, 1, 4, buf));
    Serial.print(F(" last="));
    Serial.print(dtostrf(p.theta, 1, 4, buf));
    Serial.print(',');
    Serial.print(dtostrf(p.rho, 1, 4, buf));
    Serial.print(F(" sum="));
    Serial.print(dtostrf(sum, 1, 1, buf));
    Serial.print(F(" us/pt="));
    Serial.print(dt / (n ? n : 1));
    Serial.print(F(" worst_us="));
    Serial.println(worst);
  }
  Serial.println(F("done"));
}

void loop() {}
