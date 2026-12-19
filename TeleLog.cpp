#include "TeleLog.h"
#include <Arduino.h>
#include <esp_system.h>
#include <string.h>

// Config
// Balance Bot: the boot dump is not used here; a small ring saves ~1.3 kB heap.
static const int TELE_BUF_LEN = 8;

// Ring buffer storage
static TeleLogEntry teleBuf[TELE_BUF_LEN];
static volatile int teleIdx = 0;      // next write index (0..TELE_BUF_LEN-1)
static volatile bool teleInited = false;

// Initialize telemetry buffer
void tele_init() {
  if (teleInited) return;
  memset((void*)teleBuf, 0, sizeof(teleBuf));
  teleIdx = 0;
  teleInited = true;
}

// Push a telemetry entry into the ring buffer.
void tele_push(float angle, int outPct, float batt) {
  if (!teleInited) tele_init();

  TeleLogEntry e;
  e.t = millis();
  e.angle = angle;
  e.outPct = outPct;
  e.batt = batt;
  e.freeHeap = (int)ESP.getFreeHeap();

  noInterrupts();
  teleBuf[teleIdx] = e;
  teleIdx = (teleIdx + 1) % TELE_BUF_LEN;
  interrupts();
}

// Dump the recent telemetry buffer to Serial in chronological order.
void tele_dumpRecent() {
  if (!teleInited) tele_init();

  Serial.println(F("=== Recent telemetry dump ==="));

  // Start from the oldest entry: teleIdx is next write index, so oldest is teleIdx
  int start = teleIdx;
  for (int i = 0; i < TELE_BUF_LEN; ++i) {
    int idx = (start + i) % TELE_BUF_LEN;
    TeleLogEntry &e = teleBuf[idx];
    if (e.t == 0) continue; // empty slot
    Serial.printf("%lu ms | ANG:%+.2f° | OUT:%3d%% | BATT:%.2f V | HEAP:%d\n",
                  (unsigned long)e.t, e.angle, e.outPct, e.batt, e.freeHeap);
  }

  Serial.println(F("=== end dump ==="));
}
