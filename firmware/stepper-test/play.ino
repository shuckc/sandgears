// Unattended play: a button on the E_T (extruder thermistor) input plays the
// next preset; the table then waits for the next press.
// SPDX-License-Identifier: MIT
//
// E_T is PA7 (Sanguino 24), with a 4.7k pull-up on the board: a switch to
// ground reads LOW closed, HIGH open. A press is a debounced *change* (open,
// for a normally-closed button, or close), so a floating input never plays.
// Presses while anything is moving are ignored. Not homed since power-up:
// home all first. The next preset (the on-board generators in order, at full
// size) is saved, so the cycle carries on after a power cycle.
// Arduino puts this tab after calib.ino and motion.ino: it uses the main
// tab's globals and the other tabs' functions only.

#include <sandgen.h>

const uint8_t PIN_PLAY_BTN = 24;  // E_T input
// D1 (PIN_LED_D1, lit when high) shows readiness: flashing until home all has
// succeeded since power-up (and while homing), solid while idle (a press would
// start a pattern), off while a pattern, move or click job runs.
const unsigned long LED_FLASH_MS = 250;
const unsigned long PLAY_DEBOUNCE_MS = 30;

static uint8_t playMode = 0;  // 0 off, 1 play when the button opens (NC), 2 when it closes (NO); saved
static uint8_t playNext = 0;  // index of the next generator; saved
static bool playPending = false;  // start a pattern once home all finishes
static bool btnStable = false, btnLast = false;
static unsigned long btnChangeMs = 0;

uint8_t playGetSetting(uint8_t i) { return i == 0 ? playMode : playNext; }
void playSetSetting(uint8_t i, uint8_t v) {
  if (i == 0) playMode = v <= 2 ? v : 0;
  else playNext = v < sandgen::count() ? v : 0;
}

void playInit() {
  pinMode(PIN_LED_D1, OUTPUT);
  digitalWrite(PIN_LED_D1, LOW);
  pinMode(PIN_PLAY_BTN, INPUT);  // the board's pull-up, no internal one needed
  btnStable = btnLast = digitalRead(PIN_PLAY_BTN);
  btnChangeMs = millis();
}

static bool playIdle() {
  return !motionBusy() && !calActive() && !axes[AX_X].busy && !axes[AX_Y].busy && !axes[AX_X].homing &&
         !axes[AX_Y].homing;
}

static void playStart() {
  uint8_t n = sandgen::count();
  if (playNext >= n) playNext = 0;
  char key[24];
  strncpy(key, sandgen::at(playNext)->key(), sizeof(key) - 1);
  key[sizeof(key) - 1] = 0;
  Serial.print(F("play: preset "));
  Serial.print(playNext + 1);
  Serial.print('/');
  Serial.print(n);
  Serial.print(' ');
  Serial.println(key);
  playNext = (playNext + 1) % n;
  saveSettings();
  cmdGen(key);  // full size (rmax defaults to the rlimit radius), the bspeed setting
}

// A press: the button, or "next" typed.
void playPress() {
  if (!playIdle() || playPending) {
    Serial.println(F("play: busy, press ignored"));
    return;
  }
  if (!homedAll) {
    Serial.println(F("play: not homed since power-up: home all first"));
    calStart();
    playPending = calActive();
    return;
  }
  playStart();
}

static void ledService() {
  bool on;
  if (!homedAll || calActive() || playPending) on = (millis() / LED_FLASH_MS) % 2;  // not ready yet
  else on = playIdle();                                                            // solid: ready
  digitalWrite(PIN_LED_D1, on ? HIGH : LOW);
}

void playService() {
  ledService();
  if (playPending && !calActive()) {
    playPending = false;
    if (homedAll) playStart();
    else Serial.println(F("play: home all failed, not playing"));
  }
  if (playMode == 0) return;
  bool v = digitalRead(PIN_PLAY_BTN);
  if (v != btnLast) {
    btnLast = v;
    btnChangeMs = millis();
  } else if (v != btnStable && millis() - btnChangeMs >= PLAY_DEBOUNCE_MS) {
    btnStable = v;
    bool pressed = playMode == 1 ? v == HIGH : v == LOW;
    if (pressed) {
      Serial.println(F("play: button"));
      playPress();
    }
  }
}

void playStatus() {
  Serial.print(F("play: button "));
  Serial.print(playMode == 0 ? F("off") : playMode == 1 ? F("plays on opening") : F("plays on closing"));
  Serial.print(F(" (E_T reads "));
  Serial.print(digitalRead(PIN_PLAY_BTN) ? F("open") : F("closed"));
  Serial.print(F("), next preset "));
  Serial.print(playNext + 1);
  Serial.print(' ');
  Serial.print(sandgen::at(playNext < sandgen::count() ? playNext : 0)->key());
  Serial.print(F(", autohome "));
  Serial.print(autoHome ? F("on") : F("off"));
  Serial.print(F(", homed since power-up "));
  Serial.println(homedAll ? F("yes") : F("no"));
}
