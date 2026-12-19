#pragma once

// =====================================================================
// Genum_BALANCE_BOT — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: ModeManager.h — mode engine: mode registry, single command path
//       (T-1), failsafe, STATE/CAP=STUB/NACK broadcast, per-mode
//       availability (LIVE/WIP/CS) + transport-aware drive gate
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================
#include <Arduino.h>
#include "Config.h"
#include "MotorControl.h"
#include "ParamsStore.h"
#include "CommInterface.h"
#include "OledDisplay.h"
#include "SteeringServo.h"
#include <stdint.h>
#include <stddef.h>

class AutoControl;

class ModeManager {
public:
  enum class Mode : uint8_t {
    BT = 0,
    PATH,
    OBS_US,
    OBS_IR,
    MANUAL,
    AUTO,
    M2WD1M,   // D-2: 2WD1M-compat tank steer (signed SPD + SERVO)
    MODE_LAST
  };
  // U-79 (2026-10-03, owner ruling): ESP_SER / ESP_CLI are REMOVED from the
  // registry entirely. The Wi-Fi web layer is the always-on connection
  // channel (v2 R-4) — a "webserver mode" token was a SECOND Wi-Fi setup
  // that only ever rendered COMING SOON and gated drive (the owner's
  // "webpage controls stopped working": the page had switched the car into
  // the stub). No token, no trap. Legacy wire aliases for them are gone too;
  // sending one now earns a NACK;UNKNOWN_MODE. NVS parity: old stored mode
  // indices 1/2 (SERVER/CLIENT) now name CS modes, which applyBootState()
  // already refuses — donor-era NVS cannot restore them.

  static constexpr int MODE_COUNT = static_cast<int>(Mode::MODE_LAST);

  // Per-mode availability announced to controllers (CAPS broadcast / JSON
  // "caps"). LIVE = functional now, WIP = in progress, CS = coming soon.
  //   isStub() == (avail != LIVE)  → WIP and CS are both inert for driving.
  enum class ModeAvail : uint8_t {
    LIVE = 0,
    WIP,
    CS
  };

  // Transport the command arrived on. T-29 intent: acceptsBtDrive scopes the
  // BLUETOOTH transport only; WIRE (WebSocket/HTTP) drive only needs the mode
  // LIVE and drive-capable. This fixed the v1.5.0 regression where ESP_SER
  // drove over neither channel.
  enum class CmdSource : uint8_t {
    BLUETOOTH = 0,
    WIRE
  };

  using NowFn = uint32_t(*)();

  ModeManager(MotorControl* motor, CommInterface* primaryComm, OledDisplay* oled);
  ~ModeManager();

  void setMode(Mode newMode);
  /** One implementation of the mode walk for every caller: the GPIO switch
   *  (.ino) uses the default +1, and MODECYCLE/MODENEXT/MODEPREV (U-95 Phase 3
   *  tokens) pass ±1 so the page and app all get the SAME behaviour.
   *  Wraps both directions: +1 past the last registry row returns to 0, -1
   *  below 0 lands on MODE_COUNT-1. */
  void cycleMode(int delta = 1);
  void handleCommand(const char* cmd, CmdSource src = CmdSource::BLUETOOTH);
  void run();
  void checkFailsafe();
  void resetFailsafe();
  /** T3 (2026-11-26 device round): the true->false link edge. Drops the held
   *  drive values to boot defaults and repaints the panel idle in the SAME
   *  tick — the 1 s STATE broadcast cannot do it because the client that
   *  would render it is gone. Called from checkFailsafe()'s edge detector. */
  void onLinkLost();
  /** T10: FACTORY;RESET erased `botcfg`; this puts the running session back to
   *  the same defaults in RAM (mode, speed, trim, steer limit) and repaints.
   *  Shares resetHeldDriveState() with onLinkLost() so the two cannot drift. */
  void factoryResetState();
  void setComm(CommInterface* newComm);
  void setAuxComm(CommInterface* aux);
  void setExtraInfo(const char* info);
  // R-20: real steering servo command path (2WD1M drive/trim/failsafe).
  void commandSteering(int angle) { steeringServo_.driveAngle(angle); }
  int steeringAngle() const { return steeringServo_.angle(); }
  // 3.0.8: how hard the bridge is about to work (0..255 magnitude as the
  // sender uses it), so the servo can rate-limit itself above the trigger.
  // Called from TwoWD1M::applyDrive() BEFORE the angle is commanded.
  void setMotorDemandPercent(int speedMag) {
    int pct = (speedMag <= 0) ? 0 : (speedMag * 100) / 255;
    if (pct > 100) pct = 100;
    steeringServo_.setMotorDuty(static_cast<uint8_t>(pct));
  }
  // 3.0.8: finish any rate-limited steering move; serviced from run().
  void serviceSteering() { steeringServo_.service(); }
  int16_t getDriveTrim() const { return driveTrim_; }
  void setDriveTrim(int16_t t);
  static constexpr int TRIM_RANGE = 45;

  // v1.0.1 (owner OLED directive 2026-09-28): the dashboard must ALWAYS show
  // which link method is connected - pronto - and the transport type under it
  // (SPP / BLE / WebServer / WebClient / RF). Computed each run() from live
  // transport truth: BT (SPP) > WiFi (WebServer WS clients, else WebServer AP/
  // STA) > none. Pushed to the OLED as a two-part context string.
  struct LinkInfo {
    const char* method;  // "Bluetooth" / "WiFi" / "None"
    const char* type;    // "SPP" / "WebServer" / "AP ready" / "WiFi" / "--"
    bool connected;
  };
  LinkInfo currentLink() const;
  void pushLinkInfo();
  void pushTransportToggles();   // U-107: the U-105 toggles drive the OLED rows
  void pushExclusiveMode();      // U-107c: hide connection rows when one link active
  size_t getStatusText(char* buf, size_t bufLen) const;
  int getSpeed() const;
  Mode getMode() const;
  const char* getModeString() const;
  bool isConnectedNowPublic() const;
  void setNowProvider(NowFn nowFn);
  void handleIncomingPayload(const char* payload);

  // AUTO mode controller (ported from old Genum_SELF_BALANCE_CAR).
  AutoControl* getAutoControl() { return autoControl_; }

  // U-98: Get OLED display for network cycling control
  OledDisplay* getOledDisplay() const { return oled_; }

  // ---- System-command hook (v1.4.0 provisioning) ----
  // Runs BEFORE every other command path. Return true = consumed (never a
  // mode token, so registry matching is unaffected). Used by WebServerComm
  // to intercept WIFICFG;... provisioning lines sent over Bluetooth.
  using SystemCmdFn = bool (*)(const char* cmd);
  void setSystemCommandHook(SystemCmdFn fn) { systemCmdHook_ = fn; }

  /** Queue a raw reply line for the app (WIFICFG responses). It rides the
   *  next STATE broadcast as REPLY=<text> and is then cleared. */
  void queueReply(const char* text);

  void setSpeed(int newSpeed);
  void setRampEnabled(bool en) { if (motor_) motor_->setRampEnabled(en); if (en) saveRampEnabled(true); else saveRampEnabled(false); }
  int getMaxSpeedCap() const { return maxSpeedCap_; }
  void setMaxSpeedCap(int v) { if (v < 100) v = 100; if (v > 255) v = 255; maxSpeedCap_ = v; saveMaxSpeedCap(v); }
  // 2026-12-18: car-truth getters for the WS JSON status (Wi-Fi clients need
  // the same MAXSPD / RAMP / STEER facts the Bluetooth STATE line carries).
  int getSteerLimit() const;
  bool getRampEnabled() const { return motor_ && motor_->isRampEnabled(); }

  // Allow setting mode from app strings
  void setModeFromString(const char* modeStr);

  // Get current 2WD1M trim offset.
  int getTrim() const;

  // T-13: applies the persisted boot state (last mode + speed, ParamsStore)
  // with all mode-entry side effects (motor stop, failsafe reset, OLED
  // context + immediate frame). Called from setup() AFTER webServerComm.init()
  // so a restored SERVER session can join WiFi from loop(); a fresh boot with
  // no saved state keeps the constructor defaults (BT / MIN_SPEED).
  // Does not touch the servo: beginSteeringServo() does that after the radios
  // settle, so servo inrush does not coincide with the AP+STA spike (3.0.7).
  void applyBootState();

  // 3.0.7 boot power margin: attach + centre the steering servo at the quiet
  // point in setup(), after Wi-Fi/Bluetooth bring-up.
  void beginSteeringServo();

  // ---- Mode registry (D-2: extensible, data-driven) ----
  // One entry per mode: canonical token, display name, capability flags.
  // Adding a future mode = add a Mode + a REGISTRY row; the dispatch,
  // STATE emission and token mapping read from here (kills the F-21/F-23
  // token-drift class structurally).
  struct ModeEntry {
    Mode mode;
    const char* token;       // canonical protocol token (MODE_CMDS[] parity)
    const char* displayName; // human-readable (OLED only, never protocol)
    bool usesSignedSpd;      // accepts signed SPD±255 (2WD1M-style handler)
    bool runsAutonomous;     // command silence is normal (failsafe exemption)
    bool acceptsDrive;       // T-17 (W-13): accepts F/B/L/R/S direction letters
    ModeAvail avail;         // LIVE / WIP / CS — announced via CAPS + "stub" JSON
    bool acceptsBtDrive;     // T-29: Bluetooth transport may DRIVE this mode
                             // (system commands stay universal; WIRE transport
                             // only needs avail==LIVE + acceptsDrive)
    bool isStub() const { return avail != ModeAvail::LIVE; }  // WIP + CS inert
  };
  static const ModeEntry MODE_REGISTRY[MODE_COUNT];
  static const ModeEntry& registryFor(Mode m);
  static const char* modeToCommandToken(Mode m);
  const char* getModeToken() const;

  /** T-19 (W-10): true when the current mode is not LIVE (WIP or CS). */
  bool isCurrentModeStub() const { return registryFor(currentMode_).isStub(); }

  /** Fleet availability map for clients, built from MODE_REGISTRY in device
   *  order — for THIS project: "4WD4M:CS;PATH:CS;…;2WD1M:LIVE" (2WD1M is the
   *  live mode; 4WD4M is the retained CS alias). Sent on STATE lines as
   *  CAPS;... and in WS JSON "caps".
   *  The example previously shown here read "4WD4M:LIVE;ESP_SER:LIVE;…", which
   *  this car cannot emit: ESP_SER was removed from the registry in U-79 and
   *  4WD4M is not the live mode here.
   *  TRACKS/GUIDE.md documents the corrected CAPS line. */
void buildCapsMap(char* buf, size_t bufLen) const;

  // ---- Authoritative state (F-22) ----
  void sendState();
  /** T-35: sendState() to an EXPLICIT transport. Used when the caller needs the
   *  frame to leave over a named link rather than the current `comm_` — the
   *  REPLY= fan-out sends to both transports when an app command needs a
   *  confirmation. (The old comment here described "a no-op web transport in
   *  ESP_SER"; there is no such thing — comm_ is the always-on web layer, set
   *  once in setup(), and ESP_SER no longer exists.) Shares sendState()'s
   *  formatter, so pendingReply_ (REPLY=…) rides the line exactly once. */
  void sendStateOn(CommInterface& comm);
  void setStatusText(const char* s);
  /** Whitelisted protocol status word for the current status text (F-23). */
  void getStatusWord(char* buf, size_t bufLen) const;

private:
  const char* modeToString(Mode m) const;
  bool isConnectedNow() const;
  /** The ONE definition of "back to boot defaults" for held DRIVE state —
   *  shared by the link-loss edge and the factory wipe (T3/T10). Persisted
   *  calibration (trim) is deliberately not part of it. */
  void resetHeldDriveState();
  void composeAutoFrame();
  void buildAutoExtraAndDraw();

  MotorControl* motor_;
  SteeringServo steeringServo_;  // R-20 real steering servo (D27)
  int16_t driveTrim_ = 0;
  CommInterface* comm_;
  CommInterface* auxComm_;
  OledDisplay* oled_;

  Mode currentMode_;
  uint32_t lastCommandTimeMs_;
  uint16_t speed_;
  int maxSpeedCap_ = 255;

  // v1.0.1: two-part link context for the OLED ("method|type").
  static constexpr size_t LINK_BUF_LEN = 40;
  char linkContext_[LINK_BUF_LEN];
  // U-107 (2026-10-13): last-pushed U-105 transport toggles, so the OLED rows
  // are updated only when they actually change (and repainted at once).
  bool lastWifiOn_ = true;
  bool lastBtOn_ = true;
  // U-107c: last pushed exclusive mode, so pushExclusiveMode() only repaints on change.
  bool lastExclusiveMode_ = false;
  // 96: the STA row is "pct,rssi,ip,<ssid>" (~59 bytes) and the AP row
  // "AP:<name>,<ip>" - at most ~54 bytes (32-char AP name + 15-char IP).
  // — v1.2.4 shows the car's CURRENT IP (not the broadcast), so no |BC= payload
  // rides extraInfo anymore, and the "|Nets:" tail that needed the headroom
  // went with the OLED "[n/m]" badge on 2026-10-10 (its only reader). The 96
  // stays: already paid for, and headroom is cheap. Member lives in the
  // heap-backed ModeManager, not a hot wire.
  static constexpr size_t EXTRA_INFO_LEN = 96;
  static constexpr size_t STATUS_TEXT_LEN = 64;
  char extraInfo_[EXTRA_INFO_LEN];
  char netInfo_[EXTRA_INFO_LEN];  // network truth kept apart from AUTO PID extras
  char lastOledExtra_[EXTRA_INFO_LEN];
  mutable char statusText_[STATUS_TEXT_LEN];

  // 4.0.3: non-blocking line assembly for the Bluetooth byte stream. A SPP
  // packet can split a line across reads; bytes wait here until '\n' arrives
  // so no command is ever cut in half or held back by a read timeout.
  static constexpr size_t AUX_LINE_LEN = 128;
  char auxLineBuf_[AUX_LINE_LEN];
  size_t auxLineLen_ = 0;

  bool failsafeActive_;
  uint32_t failsafeStartMs_;
  bool readyDisplayed_;

  bool lastConnected_;

  uint32_t lastOledMs_;
  char lastOledStatus_[STATUS_TEXT_LEN];

  uint32_t lastStateMs_;

  SystemCmdFn systemCmdHook_;

  // v1.4.0: reply text produced by the system-command hook (WIFICFG replies).
  // sendState() appends it as REPLY=<text> on the next STATE line when set.
  //
  // D7 (U-68, 2026-10-02): this was 64 bytes while the hook builds its reply
  // in 160 — so a `ROUTERS;<ownAP>;<ssid>…` list was SILENTLY TRUNCATED at 63
  // characters, right where it matters: with two or three saved routers the
  // answer stopped mid-list. Nobody noticed because the app discarded the
  // reply entirely (that was D2). Now that the answer is consumed, a truncated
  // one would be a wrong one, so the buffer matches the largest reply the hook
  // can build (a full saved-router list: 6 x 32 + separators + the own AP).
  //
  // It rides ONE STATE line, so the STATE builder's own buffer must be able to
  // hold it — see sendStateOn()'s `buf`.
  char pendingReply_[192];

  // T-13: debounced NVS persistence (mode + speed). scheduleModeSpeedPersist()
  // is called from every path that modifies the authoritative mode/speed;
  // flushModeSpeedPersistIfDue() runs once per loop and writes only when the
  // debounce window has elapsed. Mirrors the Genum_2WD1M_CAR reference.
  void scheduleModeSpeedPersist();
  void flushModeSpeedPersistIfDue();

  // Commit a pending mode/speed write immediately (STOP / link loss).
  void flushModeSpeedPersistNow();
  bool pendingModeSpeedSave_;
  uint32_t modeSpeedSaveMs_;
  static constexpr unsigned long MODE_SPEED_SAVE_DEBOUNCE_MS = 1000;

  NowFn nowFn_;

  // ---- AUTO mode state (ported from old Genum_SELF_BALANCE_CAR) ----
  AutoControl* autoControl_;
  uint32_t lastBtMs_;
  struct Telemetry {
    bool hasKp; float kp;
    bool hasKi; float ki;
    bool hasKd; float kd;
    bool hasOut; int out;
    bool hasOff; float off;
    void clearRuntimeOnly() { hasOut = false; }
  } currentTelemetry_;
};