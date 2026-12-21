#pragma once

class TwoWire;

#include "MotorControl.h"
#include "OledDisplay.h"
#include "ModeManager.h"
#include "ParamsStore.h"
#include <stdint.h>

struct PIDState {
  float Kp;
  float Ki;
  float Kd;
  float integral;
  float prevError;
};

class AutoControl {
public:
  AutoControl(MotorControl* motor, OledDisplay* oled, ModeManager* modeMgr);
  ~AutoControl();

  bool beginSensors(TwoWire &wire);
  void run();

  void resetFall();
  // persist=false is for values just loaded from NVS: no write-back, no
  // persist task allocation during boot (keeps ~3 kB heap free for the radios).
  void setPID(float kp, float ki, float kd, bool persist = true);
  void getPIDGains(float &kp, float &ki, float &kd) const;
  void setImuOffset(float off);
  float getImuOffset() const;

  void setExternalOutput(int outPercent);
  void clearExternalOutput();

  float getTiltAngle() const;
  int getLastOut() const;
  bool isParamsInitialized() const;

  void setObstacleCallback(bool (*cb)());
  bool hasObstacle() const;

  bool loadParamsIfExists(PersistedParams &p);
  void saveParams(const PersistedParams &p);
  void persistParamsIfDue(unsigned long now);

  // persist=false: value came from NVS at boot; do not write it back.
  void applyReceivedTelemetry(const PersistedParams &p, bool persist = true);

  void calibrateImuOffset();
  static float normalizeAngle180(float a);

private:
  MotorControl* motor_;
  OledDisplay* oled_;
  ModeManager* modeMgr_;

  bool imuInitialized_;
  unsigned long lastLoopUs_;
  float tiltAngleDeg_;
  float gyroBiasX_;
  float alpha_;
  float imuPitchOffsetDeg_;

  PIDState pid_;

  bool useExternalOutput_;
  int externalOutPercent_;

  int lastOut_;
  bool paramsInitialized_;
  PersistedParams lastSavedParams_;
  bool lastSavedParamsValid_;
  unsigned long lastPersistMs_;

  bool hasFallen_;
  bool (*obstacleCb_)();

  float computePID(float error, float dt);
  bool readRawAccelGyro(float &ax, float &ay, float &az, float &gx, float &gy, float &gz);
  void updateTiltFromImu(float dt);

  float autoLastDutyFrac_;
};
