// AutoControl.cpp (Updated to use centralized Config.h constants)
#include "AutoControl.h"
#include "ParamsStore.h"
#include "TeleLog.h"
#include "Config.h"
#include <math.h>
#include <Wire.h>
#include <string.h>
#include "esp_task_wdt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static constexpr uint8_t MPU6050_ADDR = 0x68;
static constexpr uint8_t REG_PWR_MGMT_1 = 0x6B;
static constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
static constexpr uint8_t REG_GYRO_XOUT_H  = 0x43;
static constexpr float GYRO_SCALE = 131.0f;
static constexpr float ACCEL_SCALE = 16384.0f;

static constexpr float PERSIST_EPSILON = 0.0005f;
static constexpr float FALLBACK_KP = 50.0f;
static constexpr float FALLBACK_KI = 0.8f;
static constexpr float FALLBACK_KD = 3.5f;

static bool persistedParamsEqual(const PersistedParams &a, const PersistedParams &b) {
  if (a.lastOut != b.lastOut) return false;
  if (fabsf(a.kp - b.kp) > PERSIST_EPSILON) return false;
  if (fabsf(a.ki - b.ki) > PERSIST_EPSILON) return false;
  if (fabsf(a.kd - b.kd) > PERSIST_EPSILON) return false;
  if (fabsf(a.off - b.off) > PERSIST_EPSILON) return false;
  return true;
}

AutoControl::AutoControl(MotorControl* motor, OledDisplay* oled, ModeManager* modeMgr)
  : motor_(motor), oled_(oled), modeMgr_(modeMgr),
    obstacleCb_(nullptr), imuInitialized_(false),
    lastLoopUs_(0), tiltAngleDeg_(0.0f),
    gyroBiasX_(0.0f), alpha_(AUTO_FILTER_ALPHA),
    imuPitchOffsetDeg_(0.0f),
    useExternalOutput_(false), externalOutPercent_(-1),
    lastOut_(-1), paramsInitialized_(false),
    hasFallen_(false), lastPersistMs_(0),
    lastSavedParamsValid_(false), autoLastDutyFrac_(0.0f)
{
  pid_.Kp = FALLBACK_KP;
  pid_.Ki = FALLBACK_KI;
  pid_.Kd = FALLBACK_KD;
  pid_.integral = 0.0f;
  pid_.prevError = 0.0f;
}

AutoControl::~AutoControl() = default;

void AutoControl::resetFall() {
  hasFallen_ = false;
  pid_.integral = 0.0f;
  pid_.prevError = 0.0f;
  autoLastDutyFrac_ = 0.0f;
  Serial.println("[AUTO] AutoControl: fall latch reset");
}

void AutoControl::setPID(float kp, float ki, float kd, bool persist) {
  kp = constrain(kp, 0.0f, 200.0f);
  ki = constrain(ki, 0.0f, 50.0f);
  kd = constrain(kd, 0.0f, 50.0f);

  pid_.Kp = kp;
  pid_.Ki = ki;
  pid_.Kd = kd;
  pid_.integral = 0.0f;
  pid_.prevError = 0.0f;

  paramsInitialized_ = true;

  PersistedParams p;
  p.kp = pid_.Kp; p.ki = pid_.Ki; p.kd = pid_.Kd; p.off = imuPitchOffsetDeg_; p.lastOut = lastOut_;
  if (persist) paramsSaveAsync(p);
  lastSavedParams_ = p;
  lastSavedParamsValid_ = true;

  lastOut_ = 0;
  clearExternalOutput();
  resetFall();
}

void AutoControl::getPIDGains(float &kp, float &ki, float &kd) const {
  kp = pid_.Kp;
  ki = pid_.Ki;
  kd = pid_.Kd;
}

float AutoControl::computePID(float error, float dt) {
  if (dt <= 0.0f) dt = 0.001f;
  pid_.integral += error * dt;
  if (pid_.integral > INTEGRAL_LIMIT) pid_.integral = INTEGRAL_LIMIT;
  if (pid_.integral < -INTEGRAL_LIMIT) pid_.integral = -INTEGRAL_LIMIT;
  float derivative = (error - pid_.prevError) / dt;
  float output = pid_.Kp * error + pid_.Ki * pid_.integral + pid_.Kd * derivative;
  pid_.prevError = error;
  return output;
}

bool AutoControl::beginSensors(TwoWire &wire) {
  wire.begin();
  for (int attempt = 0; attempt < 3; ++attempt) {
    wire.beginTransmission(MPU6050_ADDR);
    wire.write(REG_PWR_MGMT_1);
    wire.write(0x00);
    if (wire.endTransmission() == 0) {
      vTaskDelay(pdMS_TO_TICKS(50));
      lastLoopUs_ = micros();
      imuInitialized_ = true;

      // quick bias estimate
      const int samples = 20;
      float sumGx = 0.0f;
      int valid = 0;
      for (int i = 0; i < samples; ++i) {
        float ax, ay, az, gx, gy, gz;
        if (readRawAccelGyro(ax, ay, az, gx, gy, gz)) {
          sumGx += gx;
          ++valid;
        }
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(5));
      }
      if (valid > 0) gyroBiasX_ = (sumGx / valid) / GYRO_SCALE;
      Serial.println("[AUTO] AutoControl: MPU6050 initialized");
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  imuInitialized_ = false;
  Serial.println("[AUTO] AutoControl: MPU6050 init failed after retries");
  return false;
}

bool AutoControl::readRawAccelGyro(float &ax, float &ay, float &az, float &gx, float &gy, float &gz) {
  if (!imuInitialized_) return false;
  TwoWire &wire = Wire;
  wire.beginTransmission(MPU6050_ADDR);
  wire.write(REG_ACCEL_XOUT_H);
  if (wire.endTransmission(false) != 0) return false;
  uint8_t buf[14];
  if (wire.requestFrom((int)MPU6050_ADDR, 14) != 14) return false;
  esp_task_wdt_reset();
  for (int i = 0; i < 14; ++i) buf[i] = wire.read();

  int16_t rawAx = (int16_t)((buf[0] << 8) | buf[1]);
  int16_t rawAy = (int16_t)((buf[2] << 8) | buf[3]);
  int16_t rawAz = (int16_t)((buf[4] << 8) | buf[5]);
  int16_t rawGx = (int16_t)((buf[8] << 8) | buf[9]);
  int16_t rawGy = (int16_t)((buf[10] << 8) | buf[11]);
  int16_t rawGz = (int16_t)((buf[12] << 8) | buf[13]);

  ax = (float)rawAx / ACCEL_SCALE;
  ay = (float)rawAy / ACCEL_SCALE;
  az = (float)rawAz / ACCEL_SCALE;
  gx = (float)rawGx / GYRO_SCALE;
  gy = (float)rawGy / GYRO_SCALE;
  gz = (float)rawGz / GYRO_SCALE;
  return true;
}

void AutoControl::updateTiltFromImu(float dt) {
  if (!imuInitialized_) return;
  float ax, ay, az, gx, gy, gz;
  if (!readRawAccelGyro(ax, ay, az, gx, gy, gz)) return;

  float accPitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * 180.0f / PI;
  accPitch -= imuPitchOffsetDeg_;
  float gyroX = gx - gyroBiasX_;
  tiltAngleDeg_ = alpha_ * (tiltAngleDeg_ + gyroX * dt) + (1.0f - alpha_) * accPitch;
  if (tiltAngleDeg_ > 180.0f) tiltAngleDeg_ = fmodf(tiltAngleDeg_, 360.0f);
  tiltAngleDeg_ = AutoControl::normalizeAngle180(tiltAngleDeg_);
}

bool AutoControl::hasObstacle() const {
  return obstacleCb_ ? obstacleCb_() : false;
}

void AutoControl::calibrateImuOffset() {
  if (!imuInitialized_) return;
  const int samples = 200;
  float sum = 0.0f;
  int valid = 0;
  for (int i = 0; i < samples; ++i) {
    float ax, ay, az, gx, gy, gz;
    if (readRawAccelGyro(ax, ay, az, gx, gy, gz)) {
      float pitch = atan2f(-ax, sqrtf(ay * ay + az * az)) * 180.0f / PI;
      sum += pitch;
      ++valid;
    }
    esp_task_wdt_reset();
    vTaskDelay(pdMS_TO_TICKS(3));
  }
  if (valid > 0) imuPitchOffsetDeg_ = sum / valid;

  paramsInitialized_ = true;
  PersistedParams p;
  p.kp = pid_.Kp; p.ki = pid_.Ki; p.kd = pid_.Kd; p.off = imuPitchOffsetDeg_; p.lastOut = lastOut_;
  paramsSaveAsync(p);
  lastSavedParams_ = p;
  lastSavedParamsValid_ = true;
  Serial.printf("[AUTO] AutoControl: calibrated OFF=%.3f queued persist\n", imuPitchOffsetDeg_);
}

void AutoControl::setImuOffset(float off) {
  imuPitchOffsetDeg_ = off;
  paramsInitialized_ = true;
  PersistedParams p;
  p.kp = pid_.Kp; p.ki = pid_.Ki; p.kd = pid_.Kd; p.off = imuPitchOffsetDeg_; p.lastOut = lastOut_;
  paramsSaveAsync(p);
  lastSavedParams_ = p;
  lastSavedParamsValid_ = true;
  Serial.printf("[AUTO] AutoControl: setImuOffset queued persist OFF=%.3f\n", imuPitchOffsetDeg_);
}

void AutoControl::setExternalOutput(int outPercent) {
  if (outPercent < 0) {
    clearExternalOutput();
    return;
  }
  if (outPercent > 100) outPercent = 100;
  useExternalOutput_ = true;
  externalOutPercent_ = outPercent;
  lastOut_ = outPercent;
  paramsInitialized_ = true;

  PersistedParams p;
  p.kp = pid_.Kp; p.ki = pid_.Ki; p.kd = pid_.Kd; p.off = imuPitchOffsetDeg_; p.lastOut = lastOut_;
  paramsSaveAsync(p);
  lastSavedParams_ = p;
  lastSavedParamsValid_ = true;
  Serial.printf("[AUTO] AutoControl: setExternalOutput OUT=%d queued persist\n", lastOut_);
}

void AutoControl::clearExternalOutput() {
  useExternalOutput_ = false;
  externalOutPercent_ = -1;
}

void AutoControl::applyReceivedTelemetry(const PersistedParams &p, bool persist) {
  pid_.Kp = p.kp;
  pid_.Ki = p.ki;
  pid_.Kd = p.kd;
  imuPitchOffsetDeg_ = p.off;
  lastOut_ = p.lastOut;
  paramsInitialized_ = true;

  if (persist) paramsSaveAsync(p);
  lastSavedParams_ = p;
  lastSavedParamsValid_ = true;
}

void AutoControl::run() {
  esp_task_wdt_reset();
  if (!motor_ || !modeMgr_) return;

  // Safety: do not drive until PID/offset are initialized
  if (!paramsInitialized_) {
    motor_->drive(Action::STOP, 0);
    lastOut_ = 0;
    return;
  }

  unsigned long nowUs = micros();
  float dt = (nowUs - lastLoopUs_) / 1e6f;
  if (dt <= 0.0f) dt = 0.001f;
  // If dt is too large (task pause), skip PID update to avoid derivative spikes
  if (dt > 0.05f) {
    lastLoopUs_ = nowUs;
    if (imuInitialized_) updateTiltFromImu(0.0f);
    return;
  }
  lastLoopUs_ = nowUs;

  // Quick raw read to get recent gyro for fall detection (non-blocking if fails)
  // Yield first so the connection layer (WebSocket/HTTP/BT) stays responsive
  // in AUTO mode — connections must be global and stable at all times.
  yield();
  esp_task_wdt_reset();
  float ax, ay, az, gx, gy, gz;
  bool haveRaw = false;
  if (imuInitialized_) {
    if (readRawAccelGyro(ax, ay, az, gx, gy, gz)) {
      haveRaw = true;
    }
  }

  if (imuInitialized_) updateTiltFromImu(dt);

  // Use tiltAngleDeg_ as measured angle; clamp to +/-90 for PID stability
  float angle = tiltAngleDeg_;
  if (angle > 90.0f) angle = 90.0f;
  if (angle < -90.0f) angle = -90.0f;

  // Immediate fall detection using angular rate (fast rotation) or large angle
  const float GYRO_FALL_THRESHOLD = 250.0f; // deg/s (tune)
  const float ANGLE_IMMEDIATE_STOP = 40.0f; // deg (stop earlier)
  if (haveRaw) {
    float absGx = fabsf(gx - gyroBiasX_);
    if (absGx > GYRO_FALL_THRESHOLD || fabsf(angle) > ANGLE_IMMEDIATE_STOP) {
      motor_->drive(Action::STOP, 0);
      hasFallen_ = true;
      lastOut_ = 0;
      // Rate-limit the fall log: this runs every loop while the bot lies over.
      static unsigned long lastFallPrintMs = 0;
      if (millis() - lastFallPrintMs >= 1000) {
        lastFallPrintMs = millis();
        Serial.printf("[AUTO][FALL] Immediate stop: ANG=%.2f GYRO=%.1f\n", angle, absGx);
      }
      esp_task_wdt_reset();
      yield();
      return;
    }
  } else {
    if (fabsf(angle) > AUTO_TILT_LIMIT_DEG) {
      motor_->drive(Action::STOP, 0);
      hasFallen_ = true;
      lastOut_ = 0;
      esp_task_wdt_reset();
      yield();
      return;
    }
  }

  int speed = modeMgr_->getSpeed();
  if (speed > MAX_SPEED) speed = MAX_SPEED;
  if (speed < MIN_SPEED) speed = MIN_SPEED;

  if (ESP.getFreeHeap() < HEAP_CRITICAL_BYTES) {
    Serial.printf("[EMERGENCY] Low heap %d — stopping motors\n", ESP.getFreeHeap());
    motor_->drive(Action::STOP, 0);
    hasFallen_ = true;
    lastOut_ = 0;
    esp_task_wdt_reset();
    yield();
    return;
  }

  // PID: target is 0 degrees (upright)
  float error = 0.0f - angle;
  float pidOutput = computePID(error, dt);

  float pidMax = (float)speed * AUTO_MAX_SCALE;
  if (pidOutput > pidMax) pidOutput = pidMax;
  if (pidOutput < -pidMax) pidOutput = -pidMax;

  // Map absolute pidOutput to target speed
  uint16_t targetSpeed = (uint16_t)constrain((int)fabs(pidOutput), MIN_SPEED, (int)pidMax);

  // For balancing (AUTO) we bypass soft smoothing and apply immediate duty
  float targetDutyFrac = (float)targetSpeed / (float)MAX_SPEED;
  autoLastDutyFrac_ = targetDutyFrac;
  uint16_t corrSpeed = (uint16_t)constrain((int)(autoLastDutyFrac_ * (float)MAX_SPEED), MIN_SPEED, (int)MAX_SPEED);

  // ---- FIXED: invert AUTO mapping so PID sign corrects tilt on this hardware ----
  if (pidOutput > 0.0f) {
    motor_->autoDrive(AutoAction::AUTO_BACKWARD, corrSpeed);
  } else if (pidOutput < 0.0f) {
    motor_->autoDrive(AutoAction::AUTO_FORWARD, corrSpeed);
  } else {
    motor_->autoDrive(AutoAction::AUTO_FORWARD, 0);
  }
  // ------------------------------------------------------------------------------

  if (pidMax > 0.0f) lastOut_ = (int)((fabs(pidOutput) / pidMax) * 100.0f);
  else lastOut_ = 0;

  static unsigned long lastAutoPrint = 0;
  unsigned long now = millis();
  if (now - lastAutoPrint > 200) { // throttle prints
    Serial.printf("[AUTO] ANG=%.2f PID=%.2f SPD=%u OUT=%d HEAP=%d\n",
                  angle, pidOutput, corrSpeed, lastOut_, ESP.getFreeHeap());
    lastAutoPrint = now;
  }

  tele_push(tiltAngleDeg_, lastOut_, (float)corrSpeed);

  persistParamsIfDue(millis());
  esp_task_wdt_reset();
  yield();
}

float AutoControl::normalizeAngle180(float a) {
  while (a > 180.0f) a -= 360.0f;
  while (a < -180.0f) a += 360.0f;
  return a;
}

float AutoControl::getTiltAngle() const { return tiltAngleDeg_; }
int AutoControl::getLastOut() const { return lastOut_; }
bool AutoControl::isParamsInitialized() const { return paramsInitialized_; }
float AutoControl::getImuOffset() const { return imuPitchOffsetDeg_; }
void AutoControl::setObstacleCallback(bool (*cb)()) { obstacleCb_ = cb; }
bool AutoControl::loadParamsIfExists(PersistedParams &p) { return paramsLoad(p); }
void AutoControl::saveParams(const PersistedParams &p) { paramsSaveAsync(p); }

void AutoControl::persistParamsIfDue(unsigned long now) {
  if (now == 0) now = millis();
  if (now - lastPersistMs_ < AUTO_PERSIST_INTERVAL_MS) return;

  PersistedParams cur;
  cur.kp = pid_.Kp;
  cur.ki = pid_.Ki;
  cur.kd = pid_.Kd;
  cur.off = imuPitchOffsetDeg_;
  cur.lastOut = lastOut_;

  if (lastSavedParamsValid_ && persistedParamsEqual(cur, lastSavedParams_)) {
    lastPersistMs_ = now;
    return;
  }

  bool queued = paramsSaveAsync(cur);
  if (queued) {
    lastSavedParams_ = cur;
    lastSavedParamsValid_ = true;
    lastPersistMs_ = now;
  } else {
    lastPersistMs_ = now;
  }
}
