#pragma once

// =====================================================================
// Genum_2WD1M_CAR — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: BluetoothComm.h — Bluetooth SPP transport (pure transport; T-1);
//       restart() feeds the T-7b hard-restart watchdog
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================
#include "CommInterface.h"
#include <BluetoothSerial.h>
#include <Arduino.h>

class BluetoothComm : public CommInterface {
public:
  BluetoothComm() = default;
  ~BluetoothComm() override = default;

  BluetoothComm(const BluetoothComm&) = delete;
  BluetoothComm& operator=(const BluetoothComm&) = delete;

  bool begin() override;
  // U-79 / U-105: the deliberate transport switch — take BT down only when the
  // owner turns Bluetooth off. begin() is idempotent, so a later begin() brings
  // it back.
  void stop();
  bool restart();
  // 2026-12-01: user/app deliberately dropped the link. Mark the current
  // attachment dead immediately instead of waiting for the liveness window.
  void markClientDropped();
  // U-110: is SPP advertising right now? The .ino's transport-enforcement loop
  // uses this to keep `btUp` honest and to decide whether to retry a refused
  // SerialBT.begin() — `connected()` is false with no client, so it cannot.
  bool isStarted() const { return started_; }
  size_t available() override;
  int read() override;
  size_t readBytes(char* buf, size_t len, unsigned long timeoutMs = 0) override;
  int peek() override;
  size_t write(const char* buf, size_t len) override;
  bool send(const char* msg) override;
  void flush() override;
  bool connected() override;

  unsigned long getLastActivityMs() const { return lastActivityMs; }

private:
  // 2026-12-01 (owner bench: "the car shows connected but the app never sees
  // it"): liveness is PROGRESS IN EITHER DIRECTION, measured from the moment
  // this attachment appeared. `txSinceAttach_` only records whether the link
  // has ever carried a byte; it no longer gates the timeout — gating on it was
  // the defect, because a socket that never accepted a byte was never measured
  // and reported connected for the whole uptime.
  // `sppWedged()` is the whole rule: attached, and no byte in or out for
  // BT_SPP_STALL_MS. See Config.h.
  bool sppWedged() const;

  BluetoothSerial SerialBT;
  bool started_ = false;
  unsigned long lastActivityMs = 0;
  bool attached_ = false;
  bool txSinceAttach_ = false;
  // A phone can open the RFCOMM socket while its app is still in a stale
  // connect attempt (no REQ_STATE ever arrives). Such an attachment must not
  // own the link or park Wi-Fi: count it connected only after the app sends
  // its first byte, and drop it after BT_SPP_STALL_MS of silence.
  bool rxSinceAttach_ = false;
  unsigned long lastProgressMs_ = 0;
  unsigned long clientDroppedMs_ = 0;
};