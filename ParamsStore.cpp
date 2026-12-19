// =====================================================================
// Genum_BALANCE_BOT — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: ParamsStore.cpp — boot-state persistence (last mode + speed, T-13)
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================
#include "ParamsStore.h"
#include <Preferences.h>
#include "Config.h"
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include "esp_task_wdt.h"

static const char *PREF_NS = "botcfg";
static const char *KEY_MODE = "mode";
static const char *KEY_SPD  = "spd";
static const char *KEY_TRIM = "trim";
static const char *KEY_STEER_LIMIT = "steerlimit";
static const char *KEY_MAXSPD = "maxspd";
static const char *KEY_RAMP = "ramp";

bool loadBootState(uint8_t &mode, uint16_t &speed) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  mode = prefs.getUChar(KEY_MODE, 0xFF);
  speed = prefs.getUShort(KEY_SPD, 0xFFFF);
  prefs.end();
  if (mode == 0xFF || speed == 0xFFFF) return false;
  return true;
}

bool loadDriveTrim(int16_t &out) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  out = prefs.getShort(KEY_TRIM, 0x7FFF);
  prefs.end();
  if (out == 0x7FFF) return false;
  return true;
}
bool saveDriveTrim(int16_t v) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putShort(KEY_TRIM, v);
  prefs.end();
  return true;
}
bool loadSteerLimit(int &out) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  int v = prefs.getShort(KEY_STEER_LIMIT, 0x7FFF);
  prefs.end();
  if (v == 0x7FFF) return false;
  out = v;
  if (out < STEER_LIMIT_MIN) out = STEER_LIMIT_MIN;
  if (out > STEER_LIMIT_MAX) out = STEER_LIMIT_MAX;
  return true;
}
bool saveSteerLimit(int v) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putShort(KEY_STEER_LIMIT, (int16_t)v);
  prefs.end();
  return true;
}
bool loadMaxSpeedCap(int &out) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  int v = prefs.getShort(KEY_MAXSPD, 0x7FFF);
  prefs.end();
  if (v == 0x7FFF) return false;
  out = v;
  if (out < 100) out = 100;
  if (out > 255) out = 255;
  return true;
}
bool saveMaxSpeedCap(int v) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putShort(KEY_MAXSPD, (int16_t)v);
  prefs.end();
  return true;
}
bool loadRampEnabled(bool &out) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  bool v = prefs.getBool(KEY_RAMP, false);
  bool present = prefs.isKey(KEY_RAMP);
  prefs.end();
  if (!present) return false;
  out = v;
  return true;
}
bool saveRampEnabled(bool v) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putBool(KEY_RAMP, v);
  prefs.end();
  return true;
}
bool saveBootState(uint8_t mode, uint16_t speed) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putUChar(KEY_MODE, mode);
  prefs.putUShort(KEY_SPD, speed);
  prefs.end();
  return true;
}
// ===== AUTO mode PID/offset persistence (ported from old Genum_SELF_BALANCE_CAR) =====
static const char *KEY_INIT = "init";
static const char *KEY_KP   = "kp";
static const char *KEY_KI   = "ki";
static const char *KEY_KD   = "kd";
static const char *KEY_OFF  = "off";
static const char *KEY_OUT  = "out";

static QueueHandle_t g_persistQueue = nullptr;
static TaskHandle_t g_persistTaskHandle = nullptr;
// Balance Bot: the persist task runs with both radios up (heap is tight).
// Small queue + 2.5 kB stack saves ~1.6 kB heap; the task only writes 5 NVS floats.
static const size_t PERSIST_QUEUE_LEN = 4;
static const uint32_t PERSIST_TASK_STACK = 2560;
static const UBaseType_t PERSIST_TASK_PRIO = 3;

static bool doPreferencesSave(const PersistedParams &p) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, false)) return false;
  prefs.putFloat(KEY_KP, p.kp);
  prefs.putFloat(KEY_KI, p.ki);
  prefs.putFloat(KEY_KD, p.kd);
  prefs.putFloat(KEY_OFF, p.off);
  prefs.putInt(KEY_OUT, p.lastOut);
  prefs.putBool(KEY_INIT, true);
  prefs.end();
  Serial.printf("[PARAMS] Saved Kp=%.2f Ki=%.2f Kd=%.2f Off=%.2f Out=%d\n",
                p.kp, p.ki, p.kd, p.off, p.lastOut);
  return true;
}

static void persistTask(void* arg) {
  (void)arg;
  if (!g_persistQueue) { vTaskDelete(nullptr); return; }
  for (;;) {
    PersistedParams item;
    if (xQueueReceive(g_persistQueue, &item, portMAX_DELAY) == pdTRUE) {
      doPreferencesSave(item);
    }
  }
}

static void ensurePersistTask() {
  if (g_persistQueue && g_persistTaskHandle) return;
  if (!g_persistQueue) {
    g_persistQueue = xQueueCreate(PERSIST_QUEUE_LEN, sizeof(PersistedParams));
    if (!g_persistQueue) { Serial.println("[PARAMS] Failed to create persist queue"); return; }
  }
  if (!g_persistTaskHandle) {
    BaseType_t res = xTaskCreatePinnedToCore(
      persistTask, "persist_task", static_cast<uint32_t>(PERSIST_TASK_STACK),
      nullptr, PERSIST_TASK_PRIO, &g_persistTaskHandle, tskNO_AFFINITY);
    if (res != pdPASS) {
      Serial.println("[PARAMS] Failed to create persist task");
      if (g_persistQueue) { vQueueDelete(g_persistQueue); g_persistQueue = nullptr; }
      g_persistTaskHandle = nullptr;
    }
  }
}

bool paramsLoad(PersistedParams &out) {
  Preferences prefs;
  if (!prefs.begin(PREF_NS, true)) return false;
  bool initialized = prefs.getBool(KEY_INIT, false);
  if (!initialized) { prefs.end(); return false; }
  out.kp = prefs.getFloat(KEY_KP, 0.0f);
  out.ki = prefs.getFloat(KEY_KI, 0.0f);
  out.kd = prefs.getFloat(KEY_KD, 0.0f);
  out.off = prefs.getFloat(KEY_OFF, 0.0f);
  out.lastOut = prefs.getInt(KEY_OUT, -1);
  prefs.end();
  Serial.printf("[PARAMS] Loaded Kp=%.2f Ki=%.2f Kd=%.2f Off=%.2f Out=%d\n",
                out.kp, out.ki, out.kd, out.off, out.lastOut);
  return true;
}

bool paramsSaveSync(const PersistedParams &p) {
  return doPreferencesSave(p);
}

bool paramsSaveAsync(const PersistedParams &p) {
  ensurePersistTask();
  if (!g_persistQueue) return false;
  BaseType_t res = xQueueSend(g_persistQueue, &p, 0);
  if (res == pdTRUE) return true;
  PersistedParams dropped;
  if (xQueueReceive(g_persistQueue, &dropped, 0) == pdTRUE) {
    Serial.printf("[PARAMS] Persist queue full, dropped oldest entry Kp=%.2f Ki=%.2f Kd=%.2f Off=%.2f Out=%d\n",
                  dropped.kp, dropped.ki, dropped.kd, dropped.off, dropped.lastOut);
  }
  res = xQueueSend(g_persistQueue, &p, 0);
  return res == pdTRUE;
}
