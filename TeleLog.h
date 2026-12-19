#pragma once
#include <stdint.h>

struct TeleLogEntry {
  uint32_t t;      // millis()
  float angle;     // degrees
  int outPct;      // OUT %
  float batt;      // battery volts (or -1 if not measured)
  int freeHeap;    // ESP.getFreeHeap()
};

void tele_init();
void tele_push(float angle, int outPct, float batt);
void tele_dumpRecent();
