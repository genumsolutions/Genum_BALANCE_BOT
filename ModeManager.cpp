// =====================================================================
// Genum_BALANCE_BOT — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: ModeManager.cpp — mode engine: handleCommand() single path (T-1),
//       registry gating, failsafe, STATE/CAP/NACK broadcast
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================
#include "ModeManager.h"
#include "WebServerComm.h"
#include "AutoControl.h"
#include "ParamsStore.h"
#include "CrashLog.h"
#include <Arduino.h>
#include <WiFi.h>
#include <string.h>
#include <ctype.h>
#include "TwoWD1M.h"
#include "esp_task_wdt.h"

static uint32_t defaultNow() { return millis(); }

// ---- AUTO helpers (ported from old Genum_SELF_BALANCE_CAR) ----
static const char* strcasestr_simple(const char* haystack, const char* needle) {
  if (!haystack || !needle) return nullptr;
  size_t nlen = strlen(needle);
  if (nlen == 0) return haystack;
  for (const char* p = haystack; *p; ++p) {
    size_t i = 0;
    while (p[i] && needle[i] && tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) ++i;
    if (i == nlen) return p;
  }
  return nullptr;
}

static bool parseFloatToken(const char* src, const char* key, float* out) {
  const char* p = strcasestr_simple(src, key);
  if (!p) return false;
  p += strlen(key);
  if (*p == ':' || *p == '=') ++p;
  while (*p && isspace((unsigned char)*p)) ++p;
  *out = atof(p);
  return true;
}
static bool parseIntToken(const char* src, const char* key, int* out) {
  const char* p = strcasestr_simple(src, key);
  if (!p) return false;
  p += strlen(key);
  if (*p == ':' || *p == '=') ++p;
  while (*p && isspace((unsigned char)*p)) ++p;
  *out = atoi(p);
  return true;
}

// Debounced AUTO params persistence (module-local)
static PersistedParams g_pendingParams;
static bool g_pendingSaveFlag = false;
static unsigned long g_pendingSaveRequestedMs = 0;
static constexpr unsigned long PARAMS_SAVE_DEBOUNCE_MS = 1000;

static void schedulePersistParamsDebounced(const PersistedParams& p) {
  g_pendingParams = p;
  g_pendingSaveFlag = true;
  g_pendingSaveRequestedMs = millis();
}

static void flushPendingPersistIfDue() {
  if (!g_pendingSaveFlag) return;
  unsigned long now = millis();
  if (now - g_pendingSaveRequestedMs >= PARAMS_SAVE_DEBOUNCE_MS) {
    paramsSaveAsync(g_pendingParams);
    g_pendingSaveFlag = false;
    g_pendingSaveRequestedMs = now;
  }
}

// 2WD1M-compat drive handler (D-2 approved; ported from the
// Genum_SELF_BALANCE_CAR reference where it is proven on hardware).
static TwoWD1M g_2wd1mHandler;
// S-11: a car with nothing saved for steering starts at STEER_LIMIT_DEFAULT
// (30 deg), not at the old 90 ceiling. A saved value still wins on boot.
static int g_steerLimit = STEER_LIMIT_DEFAULT;

// ---- Mode registry (D-2; v2 fleet reference) ----
// token = canonical protocol token (MODE_CMDS[] parity with the ESP remote).
// Adding a future mode = new Mode enum value + one row here + (optional) a
// drive handler; dispatch, STATE emission and token mapping read from this
// table (kills the F-21/F-23 token-drift class structurally).
// Capability flags (T-17/T-19, W-13/W-10, owner matrix 2026-09-15):
//   acceptsDrive  = mode accepts F/B/L/R/S direction letters (driving mode)
//   avail         = LIVE (functional now) / WIP (in progress) / CS (coming soon).
//                   isStub()==true (WIP + CS) is announced via WS JSON
//                   "stub":true AND the CAPS;... map to all controllers, so
//                   clients mark the mode but still allow toggling to it (the
//                   car renders its own COMING SOON / IN PROGRESS frame).
// v2 ARCHITECTURE (owner ruling R-4, plan § Phase 1): the web layer is an
// ALWAYS-ON connection/setup channel, NOT a mode. ESP_SER (webserver) and
// ESP_CLI (webclient) are retired as drive modes → CS; in THIS project 2WD1M is
// the single LIVE drive mode (4WD4M survives as a CS alias) and it accepts drive
// over BOTH transports (Bluetooth via
// acceptsBtDrive, WebSocket/HTTP via the WIRE source — see handleCommand()).
const ModeManager::ModeEntry ModeManager::MODE_REGISTRY[ModeManager::MODE_COUNT] = {
  //                     token     display             sgn   auto  drive avail       btDrive
  { Mode::BT,      "4WD4M",   "4WD4M",            false, false, true,  ModeAvail::CS,   true  },
  { Mode::PATH,    "PATH",    "PATH",             false, true,  false, ModeAvail::CS,   false },
  { Mode::OBS_US,  "OBS_US",  "OBSTACLE(US)",     false, true,  false, ModeAvail::CS,   false },
  { Mode::OBS_IR,  "OBS_IR",  "OBSTACLE(IR)",     false, true,  false, ModeAvail::CS,   false },
  { Mode::MANUAL,  "MAN",     "MANUAL (RF)",      false, false, true,  ModeAvail::CS,   false },
  { Mode::AUTO,    "AUTO",    "AUTONOMOUS",       false, true,  false, ModeAvail::LIVE, false },
  { Mode::M2WD1M,  "2WD1M",   "2WD1M",            true,  false, true,  ModeAvail::LIVE, true  },
};

const ModeManager::ModeEntry& ModeManager::registryFor(Mode m) {
  for (int i = 0; i < MODE_COUNT; ++i) {
    if (MODE_REGISTRY[i].mode == m) return MODE_REGISTRY[i];
  }
  return MODE_REGISTRY[0];
}

const char* ModeManager::getModeToken() const {
  return registryFor(currentMode_).token;
}

void ModeManager::buildCapsMap(char* buf, size_t bufLen) const {
  if (!buf || bufLen == 0) return;
  buf[0] = '\0';
  size_t used = 0;
  for (int i = 0; i < MODE_COUNT; ++i) {
    const ModeEntry& e = MODE_REGISTRY[i];
    const char* state = (e.avail == ModeAvail::LIVE) ? "LIVE"
                      : (e.avail == ModeAvail::WIP)  ? "WIP"
                                                     : "CS";
    int n = snprintf(buf + used, bufLen - used, "%s:%s;", e.token, state);
    if (n < 0 || static_cast<size_t>(n) >= bufLen - used) {
      buf[used] = '\0';  // truncated; keep the complete prefix
      return;
    }
    used += static_cast<size_t>(n);
  }
  if (used > 0) buf[used - 1] = '\0';  // drop trailing ';'
}

// Map internal status text to a whitelisted protocol status word for STATE
// lines and WS JSON (guide F-23: protocol consumers must never receive
// display noise; the app whitelist is carProtocol.ts ALLOWED_DRIVE_STATUSES).
static void whitelistedStatus(const char* raw, char* out, size_t outLen) {
  static const char* const kAllowed[] = { "Forward", "Backward", "Left", "Right", "Stopped" };
  // Router/setting change notices: the status line must reflect a router or
  // setting change on the OLED, the web page and the app mirror.
  static const char* const kChange[] = {
    "Router switch", "Router saved", "Router deleted", "Routers cleared",
    "Own hotspot", "WiFi saved", "Auto-join ON", "Auto-join OFF",
    "Page ON", "Page OFF"
  };
  if (raw && raw[0]) {
    for (const char* a : kAllowed) {
      if (strncasecmp(raw, a, strlen(a)) == 0) { snprintf(out, outLen, "%s", a); return; }
    }
    if (strncasecmp(raw, "Speed", 5) == 0) { snprintf(out, outLen, "Speed set"); return; }
    for (const char* a : kChange) {
      if (strncasecmp(raw, a, strlen(a)) == 0) { snprintf(out, outLen, "%s", a); return; }
    }
  }
  // Failsafe Stop / Ready / Disconnected / mode change / stub screens are all
  // safe-stop truths on this car today.
  snprintf(out, outLen, "Stopped");
}

ModeManager::ModeManager(MotorControl* motor, CommInterface* primaryComm, OledDisplay* oled)
  : motor_(motor),
    comm_(primaryComm),
    auxComm_(nullptr),
    oled_(oled),
    currentMode_(Mode::M2WD1M),
    lastCommandTimeMs_(0),
    speed_(MIN_SPEED),
    failsafeActive_(false),
    failsafeStartMs_(0),
    readyDisplayed_(false),
    lastConnected_(false),
    lastOledMs_(0),
    lastStateMs_(0),
    systemCmdHook_(nullptr),
    pendingModeSpeedSave_(false),
    modeSpeedSaveMs_(0),
    nowFn_(defaultNow),
    autoControl_(nullptr),
    lastBtMs_(0)
{
  statusText_[0] = '\0';
  extraInfo_[0] = '\0';
  netInfo_[0] = '\0';
  lastOledExtra_[0] = '\0';
  lastOledStatus_[0] = '\0';
  pendingReply_[0] = '\0';
  linkContext_[0] = '\0';
  currentTelemetry_.hasKp = false; currentTelemetry_.kp = 0.0f;
  currentTelemetry_.hasKi = false; currentTelemetry_.ki = 0.0f;
  currentTelemetry_.hasKd = false; currentTelemetry_.kd = 0.0f;
  currentTelemetry_.hasOut = false; currentTelemetry_.out = 0;
  currentTelemetry_.hasOff = false; currentTelemetry_.off = 0.0f;
  g_2wd1mHandler.reset();
  if (motor_) autoControl_ = new AutoControl(motor_, oled_, this);
}

// v1.0.1: compute the CURRENT live link.
// Precedence: an actively-linked controller wins, then server reachability.
ModeManager::LinkInfo ModeManager::currentLink() const {
  // Precedence: an actively-LINKED controller wins (WS client, then BT SPP);
  // mere reachability (joined router / own AP broadcasting) only shows when
  // no controller is linked. The panel must always tell the truth about
  // WHO is connected right now, pronto.
  const bool btUp = auxComm_ && auxComm_->connected();
  WebServerComm* ws = WebServerComm::instance();
  const bool wsClients = ws && ws->hasWsClients();
  const bool staJoined = ws && ws->isStaJoined();
  // M3 (owner 2026-10-13): with BOTH transport toggles enabled (U-105) the U-79
  // loop keeps BOTH transports up, so the CURRENT live link is BOTH at once —
  // reporting only the web client would be the old "panel lies when a second
  // transport is live" all over again. This branch outranks the single
  // transport states precisely because both are really connected.
  if (ws && ws->wifiEnabled() && ws->btEnabled() && wsClients && btUp) {
    return {"Parallel", "BT+WiFi", true};
  }
  if (wsClients) return {"WiFi", "WebServer", true};
  if (btUp) return {"Bluetooth", "SPP", true};
  // An associated STA with no app client is NOT a live control link: the OLED
  // must not freeze on the router and hide Bluetooth. Show the idle screen.
  (void)staJoined;
  if (ws && (ws->apBroadcastId()[0] != '\0')) return {"None", "AP ready", false};
  return {"None", "--", false};
}

void ModeManager::pushLinkInfo() {
  LinkInfo li = currentLink();
  char ctx[LINK_BUF_LEN];
  snprintf(ctx, sizeof(ctx), "%s|%s", li.method, li.type);
  if (strcmp(ctx, linkContext_) == 0) return;  // unchanged - no repaint
  strncpy(linkContext_, ctx, LINK_BUF_LEN - 1);
  linkContext_[LINK_BUF_LEN - 1] = '\0';
  if (oled_) {
    oled_->setLinkContext(li.method, li.type, li.connected);
    // Pronto: a link change must repaint NOW, not wait for the next status
    // change. draw() consumes the OLED's linkDirty flag so this frame lands.
    oled_->draw(statusText_, speed_, isConnectedNow(), getModeString(), extraInfo_);
  }
}

// U-107 (owner 2026-10-13): the last-two-rows rule follows the U-105 transport
// toggles. WebServerComm owns them (`WIFICFG;WIFI|BT`); push them to the OLED on
// CHANGE so a toggle repaints the panel at once instead of waiting a tick.
void ModeManager::pushTransportToggles() {
  WebServerComm* ws = WebServerComm::instance();
  const bool w = ws ? ws->wifiEnabled() : true;
  const bool b = ws ? ws->btEnabled() : true;
  if (w == lastWifiOn_ && b == lastBtOn_) return;   // unchanged - no repaint
  lastWifiOn_ = w;
  lastBtOn_ = b;
  if (!oled_) return;
  oled_->setTransportToggles(w, b);
  // Pronto: setTransportToggles() set linkDirty, so this frame lands now.
  oled_->draw(statusText_, speed_, isConnectedNow(), getModeString(), extraInfo_);
}

// U-107c: push exclusive mode to OLED. When one connection is active and both
// transports are enabled (the other is parked), hide connection-method rows.
// Only when both are available (idle) do the BT/WiFi frames alternate.
void ModeManager::pushExclusiveMode() {
  WebServerComm* ws = WebServerComm::instance();
  const bool w = ws ? ws->wifiEnabled() : true;
  const bool b = ws ? ws->btEnabled() : true;
  const bool anyConnected = isConnectedNow();
  // Exclusive: a client is connected while both transports are ON (one parked).
  const bool exclusive = anyConnected && w && b;
  if (exclusive == lastExclusiveMode_) return;  // unchanged - no repaint
  lastExclusiveMode_ = exclusive;
  if (!oled_) return;
  oled_->setExclusiveMode(exclusive);
  // Repaint pronto so connection rows hide/show immediately.
  oled_->draw(statusText_, speed_, isConnectedNow(), getModeString(), extraInfo_);
}

void ModeManager::queueReply(const char* text) {
  if (!text || !text[0]) return;
  strncpy(pendingReply_, text, sizeof(pendingReply_) - 1);
  pendingReply_[sizeof(pendingReply_) - 1] = '\0';
}

ModeManager::~ModeManager() {
  if (autoControl_) { delete autoControl_; autoControl_ = nullptr; }
}

const char* ModeManager::modeToString(Mode m) const {
  return registryFor(m).displayName;  // registry-driven (D-2)
}

void ModeManager::setComm(CommInterface* newComm) {
  if (newComm) comm_ = newComm;
}

void ModeManager::setAuxComm(CommInterface* aux) {
  auxComm_ = aux;
}

// AUTO: compose the PID/offset extras line + live tilt status (no drawing).
// Ported from the old Genum_SELF_BALANCE_CAR composeOledFrame().
void ModeManager::composeAutoFrame() {
  if (currentMode_ != Mode::AUTO) return;  // AUTO dashboard only
  float showKp = 0.0f, showKi = 0.0f, showKd = 0.0f, showOff = 0.0f;
  int showOut = -1;
  if (currentTelemetry_.hasKp) showKp = currentTelemetry_.kp;
  if (currentTelemetry_.hasKi) showKi = currentTelemetry_.ki;
  if (currentTelemetry_.hasKd) showKd = currentTelemetry_.kd;
  if (currentTelemetry_.hasOff) showOff = currentTelemetry_.off;
  if (currentTelemetry_.hasOut) showOut = currentTelemetry_.out;
  if (autoControl_) {
    float kp = 0.0f, ki = 0.0f, kd = 0.0f;
    autoControl_->getPIDGains(kp, ki, kd);
    if (!currentTelemetry_.hasKp) showKp = kp;
    if (!currentTelemetry_.hasKi) showKi = ki;
    if (!currentTelemetry_.hasKd) showKd = kd;
    if (!currentTelemetry_.hasOff) showOff = autoControl_->getImuOffset();
    int acOut = autoControl_->getLastOut();
    if (acOut >= 0 && !currentTelemetry_.hasOut) showOut = acOut;
  }
  int obsVal = 0;  // no obstacle sensor is wired on this car
  int fsVal = failsafeActive_ ? 1 : 0;
  int spdVal = static_cast<int>(speed_);
  if (showOut >= 0) {
    snprintf(extraInfo_, EXTRA_INFO_LEN,
             "Kp=%.3f,Ki=%.3f,Kd=%.3f,OUT=%03d%%,OFF=%+.2fdeg,OBS=%d,FS=%d,SPD=%d",
             showKp, showKi, showKd, showOut, showOff, obsVal, fsVal, spdVal);
  } else {
    snprintf(extraInfo_, EXTRA_INFO_LEN,
             "Kp=%.3f,Ki=%.3f,Kd=%.3f,OFF=%+.2fdeg,OBS=%d,FS=%d,SPD=%d",
             showKp, showKi, showKd, showOff, obsVal, fsVal, spdVal);
  }
  if (autoControl_) {
    float ang = autoControl_->getTiltAngle();
    snprintf(statusText_, STATUS_TEXT_LEN, "%+.2f", ang);
  }
}

void ModeManager::buildAutoExtraAndDraw() {
  if (!oled_ || currentMode_ != Mode::AUTO) return;
  composeAutoFrame();
  oled_->draw(statusText_, speed_, isConnectedNow(), getModeString(), extraInfo_);
  strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
  lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
  strncpy(lastOledExtra_, extraInfo_, EXTRA_INFO_LEN - 1);
  lastOledExtra_[EXTRA_INFO_LEN - 1] = '\0';
  lastOledMs_ = nowFn_();
}

void ModeManager::setExtraInfo(const char* info) {
  // Network truth is kept in netInfo_ so AUTO's PID extras never erase it.
  if (info) {
    strncpy(netInfo_, info, EXTRA_INFO_LEN - 1);
    netInfo_[EXTRA_INFO_LEN - 1] = '\0';
  } else {
    netInfo_[0] = '\0';
  }
  // AUTO renders its own dashboard (PID fields), not the network rows.
  if (currentMode_ == Mode::AUTO) return;
  const char* shown = netInfo_;
  // U-72: THE OLED WAS NOT REPAINTED WHEN THE NETWORK CHANGED.
  //
  // `setExtraInfo()` used to copy the string and nothing else. The display was
  // repainted ONLY by unrelated events - sendState(), a command, a mode change -
  // so `updateExtraInfo()` (which runs every second and holds the real joined
  // SSID / IP) updated a buffer nobody looked at. The owner's report - *"the
  // oled shows the wrong wifi detail and is not sync with the car's state"* - is
  // exactly this: the data was correct and the picture was stale, which from the
  // bench is indistinguishable from the data being wrong.
  //
  // Repaint ONLY when the content actually changed (the guard is what keeps this
  // from repainting 1x/second forever), and repaint straight away rather than
  // waiting for the next unrelated event - which is what "pronto" requires.
  char next[EXTRA_INFO_LEN];
  strncpy(next, shown, EXTRA_INFO_LEN - 1);
  next[EXTRA_INFO_LEN - 1] = '\0';
  if (strcmp(next, extraInfo_) == 0) return;
  strncpy(extraInfo_, next, EXTRA_INFO_LEN - 1);
  extraInfo_[EXTRA_INFO_LEN - 1] = '\0';
  if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), getModeString(), extraInfo_);
}

int ModeManager::getSpeed() const { return static_cast<int>(speed_); }
ModeManager::Mode ModeManager::getMode() const { return currentMode_; }
const char* ModeManager::getModeString() const { return modeToString(currentMode_); }
bool ModeManager::isConnectedNowPublic() const { return isConnectedNow(); }

void ModeManager::setMode(Mode newMode) {
  Mode prevMode = currentMode_;
  currentMode_ = newMode;
  if (motor_) motor_->drive(Action::STOP, 0);
  g_2wd1mHandler.reset();  // clear 2WD1M joystick state on mode entry
  if (newMode == Mode::M2WD1M) steeringServo_.center();

  // AUTO mode entry/exit (ported from old Genum_SELF_BALANCE_CAR).
  if (autoControl_ && newMode != Mode::AUTO) {
    autoControl_->resetFall();
  }
  if (autoControl_ && newMode == Mode::AUTO) {
    if (motor_) motor_->drive(Action::STOP, 0);
    PersistedParams persisted;
    if (paramsLoad(persisted)) {
      autoControl_->setPID(persisted.kp, persisted.ki, persisted.kd, false);
      autoControl_->setImuOffset(persisted.off);
      FW_LOG("[MODE] Applied persisted params on AUTO entry Kp=%.3f Ki=%.3f Kd=%.3f OFF=%.2f\n",
             persisted.kp, persisted.ki, persisted.kd, persisted.off);
    }
    autoControl_->resetFall();
  }
  // Leaving AUTO: put the network extras back on the OLED.
  if (newMode != Mode::AUTO) {
    strncpy(extraInfo_, netInfo_, EXTRA_INFO_LEN - 1);
    extraInfo_[EXTRA_INFO_LEN - 1] = '\0';
  }

  failsafeActive_ = false;
  readyDisplayed_ = false;
  lastCommandTimeMs_ = nowFn_();

  // T-18 (W-8): push registry truth (token + capability flags) to the OLED so
  // layout decisions never depend on display strings (2026-09-15: isStub +
  // isWip so WIP modes render an IN-PROGRESS frame, not a live dashboard).
  if (oled_) {
    oled_->setModeContext(getModeToken(),
                          registryFor(currentMode_).isStub(),
                          registryFor(currentMode_).avail == ModeAvail::WIP,
                          registryFor(currentMode_).acceptsDrive);
  }

  // v2: NO transport swapping on mode change. comm_ stays the always-on web
  // transport and auxComm_ stays Bluetooth for the whole uptime (wired once
  // in setup()); both are polled every loop() and STATE fans out to both.
  // (Donor behaviour — `comm_ = auxComm_` outside SERVER — is retired.)

  bool conn = isConnectedNow();
  snprintf(statusText_, STATUS_TEXT_LEN, "mode changed.");
  // AUTO: compose the PID/offset frame + live tilt status before drawing.
  if (currentMode_ == Mode::AUTO && autoControl_) composeAutoFrame();
  // W-9/T-18: a mode change must ALWAYS produce one immediate OLED frame —
  // bypass the status-changed check and the draw throttle (W-3-style early
  // path). MANUAL entry rendered slowly on hardware because this draw was
  // skipped when the status text repeated.
  if (oled_) oled_->draw(statusText_, speed_, conn, modeToString(currentMode_), extraInfo_);
  strncpy(lastOledExtra_, extraInfo_, EXTRA_INFO_LEN - 1);
  lastOledExtra_[EXTRA_INFO_LEN - 1] = '\0';
  strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
  lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
  lastOledMs_ = nowFn_();

  // F-22: push authoritative state so remote/app chips update instantly.
  sendState();

  // T-41 (round-3): persist the mode IMMEDIATELY (no 1 s debounce) so a reboot
  // right after a switch restores the SAME mode — the owner's ESP_CLI revert
  // (2WD1M after a while) is a candidate stale-boot-restore. Speed persist
  // stays debounced (setSpeed). Level-1 serial log so the next flash session
  // can tell a reboot-restore from a never-delivered command.
  saveBootState(static_cast<uint8_t>(currentMode_), speed_);
  FW_LOG("[MODE] set %s -> %s (speed=%d, btFed=%d)\n",
         modeToString(prevMode), modeToString(currentMode_), static_cast<int>(speed_),
         auxComm_ ? (auxComm_->connected() ? 1 : 0) : -1);

  FW_LOG_VERBOSE("Free heap (Mode change): %d\n", static_cast<int>(ESP.getFreeHeap()));
}

void ModeManager::cycleMode(int delta) {
  int step = (delta < 0) ? -1 : 1;
  int cur = static_cast<int>(currentMode_);
  // Cycle through EVERY registered mode (LIVE, WIP and CS alike), so the
  // physical button also lands on the coming-soon modes and the OLED shows
  // "COMING SOON" for them, matching the app/web dropdown. The car still
  // gates drive on a stub mode, so nothing moves while one is selected.
  int next = cur + step;
  if (next >= MODE_COUNT) next = 0;
  if (next < 0) next = MODE_COUNT - 1;
  Serial.print("[MODE] cycle button -> ");
  Serial.println(modeToString(static_cast<Mode>(next)));
  setMode(static_cast<Mode>(next));
  return;
}

static void trimWhitespace(char* s) {
  if (!s) return;
  char* start = s;
  while (*start && isspace((unsigned char)*start)) start++;
  if (start != s) memmove(s, start, strlen(start) + 1);
  size_t len = strlen(s);
  while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
}

void ModeManager::handleIncomingPayload(const char* payload) {
  // AUTO telemetry/PID parser — ported from old Genum_SELF_BALANCE_CAR.
  if (!payload) return;
  bool hasAnyPidToken = false;
  float fval = 0.0f;
  int ival = 0;

  if (parseFloatToken(payload, "Kp", &fval)) { currentTelemetry_.hasKp = true; currentTelemetry_.kp = fval; hasAnyPidToken = true; }
  if (parseFloatToken(payload, "Ki", &fval)) { currentTelemetry_.hasKi = true; currentTelemetry_.ki = fval; hasAnyPidToken = true; }
  if (parseFloatToken(payload, "Kd", &fval)) { currentTelemetry_.hasKd = true; currentTelemetry_.kd = fval; hasAnyPidToken = true; }

  if (parseIntToken(payload, "OUT", &ival)) {
    if (ival < 0) ival = 0;
    if (ival > 100) ival = 100;
    currentTelemetry_.hasOut = true;
    currentTelemetry_.out = ival;
  }
  bool hasOffToken = false;
  if (parseFloatToken(payload, "OFF", &fval)) {
    if (fval < -90.0f) fval = -90.0f;
    if (fval > 90.0f) fval = 90.0f;
    currentTelemetry_.hasOff = true;
    currentTelemetry_.off = fval;
    hasOffToken = true;
  }

  // SPD token in a combined PID payload (app/remote sends Kp..;SPD=..).
  // SPD0 from the remote's disconnect safe-stop is ignored so the stored speed
  // setting is preserved, exactly like the old self-balance firmware.
  if (parseIntToken(payload, "SPD", &ival)) {
    if (ival > 0) {
      if (ival < static_cast<int>(MIN_SPEED)) ival = static_cast<int>(MIN_SPEED);
      if (ival > static_cast<int>(MAX_SPEED)) ival = static_cast<int>(MAX_SPEED);
      speed_ = static_cast<uint16_t>(ival);
      scheduleModeSpeedPersist();
    }
  }

  if (hasAnyPidToken && autoControl_) {
    float curKp = 0.0f, curKi = 0.0f, curKd = 0.0f;
    autoControl_->getPIDGains(curKp, curKi, curKd);
    float applyKp = currentTelemetry_.hasKp ? currentTelemetry_.kp : curKp;
    float applyKi = currentTelemetry_.hasKi ? currentTelemetry_.ki : curKi;
    float applyKd = currentTelemetry_.hasKd ? currentTelemetry_.kd : curKd;
    autoControl_->setPID(applyKp, applyKi, applyKd);
    currentTelemetry_.clearRuntimeOnly();
    currentTelemetry_.hasKp = true; currentTelemetry_.kp = applyKp;
    currentTelemetry_.hasKi = true; currentTelemetry_.ki = applyKi;
    currentTelemetry_.hasKd = true; currentTelemetry_.kd = applyKd;
    if (oled_) buildAutoExtraAndDraw();
    PersistedParams p;
    p.kp = applyKp; p.ki = applyKi; p.kd = applyKd;
    p.off = currentTelemetry_.hasOff ? currentTelemetry_.off : autoControl_->getImuOffset();
    p.lastOut = currentTelemetry_.hasOut ? currentTelemetry_.out : autoControl_->getLastOut();
    schedulePersistParamsDebounced(p);
  }
  if (hasOffToken && autoControl_) {
    autoControl_->setImuOffset(currentTelemetry_.off);
    PersistedParams p;
    float kp = 0.0f, ki = 0.0f, kd = 0.0f;
    autoControl_->getPIDGains(kp, ki, kd);
    p.kp = kp; p.ki = ki; p.kd = kd;
    p.off = currentTelemetry_.off;
    p.lastOut = currentTelemetry_.hasOut ? currentTelemetry_.out : autoControl_->getLastOut();
    paramsSaveSync(p);
    currentTelemetry_.hasOff = false;
    if (oled_) buildAutoExtraAndDraw();
  }
  if (currentTelemetry_.hasOut) {
    PersistedParams p;
    float kp = 0.0f, ki = 0.0f, kd = 0.0f;
    if (autoControl_) autoControl_->getPIDGains(kp, ki, kd);
    p.kp = currentTelemetry_.hasKp ? currentTelemetry_.kp : kp;
    p.ki = currentTelemetry_.hasKi ? currentTelemetry_.ki : ki;
    p.kd = currentTelemetry_.hasKd ? currentTelemetry_.kd : kd;
    p.off = currentTelemetry_.hasOff ? currentTelemetry_.off : (autoControl_ ? autoControl_->getImuOffset() : 0.0f);
    p.lastOut = currentTelemetry_.out;
    schedulePersistParamsDebounced(p);
  }
  if (oled_) buildAutoExtraAndDraw();
}

void ModeManager::handleCommand(const char* cmdC, CmdSource src) {
  if (!cmdC) return;
  char cmdBuf[128];
  strncpy(cmdBuf, cmdC, sizeof(cmdBuf) - 1);
  cmdBuf[sizeof(cmdBuf) - 1] = '\0';
  trimWhitespace(cmdBuf);
  if (cmdBuf[0] == '\0') return;

  // v1.4.0 provisioning: system commands (WIFICFG) run before every other
  // path — they must work in every mode and never collide with mode tokens.
  if (systemCmdHook_ && systemCmdHook_(cmdBuf)) {
    return;
  }

  if (strncasecmp(cmdBuf, "CFG;", 4) == 0) {
    memmove(cmdBuf, cmdBuf + 4, strlen(cmdBuf + 4) + 1);
  }

  if (strncmp(cmdBuf, "MODE_", 5) == 0) {
    setModeFromString(cmdBuf + 5);
    return;
  }

  // U-95 Phase 3: the mode-walk tokens. cycleMode() was reachable ONLY from
  // the GPIO switch (.ino) — no token existed, so the page and the app could
  // each have grown their own implementation and both would have drifted. One
  // hook, one walk, ±1 with wrap (MAN's registry token is
  // MAN — the walk visits it like any other row; stub rows stay gated by
  // setMode()'s own rules, unchanged here). Gate rule: `mode-cycle`.
  if (strcmp(cmdBuf, "MODECYCLE") == 0 || strcmp(cmdBuf, "MODENEXT") == 0) {
    cycleMode(1);
    return;
  }
  if (strcmp(cmdBuf, "MODEPREV") == 0) {
    cycleMode(-1);
    return;
  }

  // F-22: authoritative state request (remote sends this on connect,
  // app polls it every 2s).
  if (strncasecmp(cmdBuf, "REQ_STATE", 9) == 0) {
    sendState();
    return;
  }
  // T-49 (round-5): saved-networks request — sendState() broadcasts STATE +
  // CAPS + the NETW; names line on every connected transport.
  if (strncasecmp(cmdBuf, "REQ_NETW", 8) == 0) {
    sendState();
    return;
  }

  // ---- AUTO mode commands (ported from old Genum_SELF_BALANCE_CAR) ----
  // Token-style PID/offset payloads from the app / remote (Kp=.., Ki=.., ...).
  // Require the '=' / ':' separator so words like CAL:OFFSET are not parsed as
  // an OFF token (old firmware had that collision).
  if (strcasestr_simple(cmdBuf, "Kp=") || strcasestr_simple(cmdBuf, "Kp:") ||
      strcasestr_simple(cmdBuf, "Ki=") || strcasestr_simple(cmdBuf, "Ki:") ||
      strcasestr_simple(cmdBuf, "Kd=") || strcasestr_simple(cmdBuf, "Kd:") ||
      strcasestr_simple(cmdBuf, "OUT=") || strcasestr_simple(cmdBuf, "OUT:") ||
      strcasestr_simple(cmdBuf, "OFF=") || strcasestr_simple(cmdBuf, "OFF:")) {
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    handleIncomingPayload(cmdBuf);
    return;
  }

  // PID: legacy full command (PID:KP=1,KI=2,KD=3 or PID:1,2,3)
  if (strncmp(cmdBuf, "PID:", 4) == 0) {
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    float kp = 0.0f, ki = 0.0f, kd = 0.0f;
    if (sscanf(cmdBuf + 4, "KP=%f,KI=%f,KD=%f", &kp, &ki, &kd) == 3 ||
        sscanf(cmdBuf + 4, "%f,%f,%f", &kp, &ki, &kd) == 3) {
      if (autoControl_) autoControl_->setPID(kp, ki, kd);
      PersistedParams p;
      p.kp = kp; p.ki = ki; p.kd = kd;
      p.off = autoControl_ ? autoControl_->getImuOffset() : 0.0f;
      p.lastOut = autoControl_ ? autoControl_->getLastOut() : -1;
      schedulePersistParamsDebounced(p);
      currentTelemetry_.clearRuntimeOnly();
      currentTelemetry_.hasKp = true; currentTelemetry_.kp = kp;
      currentTelemetry_.hasKi = true; currentTelemetry_.ki = ki;
      currentTelemetry_.hasKd = true; currentTelemetry_.kd = kd;
      if (oled_) buildAutoExtraAndDraw();
      snprintf(statusText_, STATUS_TEXT_LEN, "PID Updated");
      lastOledMs_ = nowFn_();
    } else {
      snprintf(statusText_, STATUS_TEXT_LEN, "PID Parse Err");
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    }
    return;
  }

  // CAL:OFFSET — calibrate the IMU pitch offset and persist it.
  if (strncmp(cmdBuf, "CAL:OFFSET", 10) == 0) {
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    if (autoControl_) {
      snprintf(statusText_, STATUS_TEXT_LEN, "Calibrating...");
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
      autoControl_->calibrateImuOffset();
      float off = autoControl_->getImuOffset();
      currentTelemetry_.hasOff = false;
      PersistedParams p;
      float kp = 0.0f, ki = 0.0f, kd = 0.0f;
      autoControl_->getPIDGains(kp, ki, kd);
      p.kp = kp; p.ki = ki; p.kd = kd; p.off = off; p.lastOut = autoControl_->getLastOut();
      paramsSaveSync(p);
      if (oled_) buildAutoExtraAndDraw();
    }
    return;
  }

  // GET:PID — reply with the current gains/offset on the active transport.
  if (strncmp(cmdBuf, "GET:PID", 7) == 0) {
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    if (comm_ && comm_->connected() && autoControl_) {
      if (!autoControl_->isParamsInitialized()) {
        const char* reply = "NO_PARAMS\n";
        comm_->write(reply, strlen(reply));
      } else {
        float kp = 0.0f, ki = 0.0f, kd = 0.0f;
        autoControl_->getPIDGains(kp, ki, kd);
        float off = autoControl_->getImuOffset();
        int lastOut = autoControl_->getLastOut();
        char reply[128];
        if (lastOut >= 0) snprintf(reply, sizeof(reply), "PID:%.2f,%.2f,%.2f;OFF:%+.2f;OUT:%03d\n", kp, ki, kd, off, lastOut);
        else snprintf(reply, sizeof(reply), "PID:%.2f,%.2f,%.2f;OFF:%+.2f\n", kp, ki, kd, off);
        comm_->write(reply, strlen(reply));
      }
    }
    return;
  }

  // R-19/R-20: TRIM / STEER / TRIPRESET accepted in live 2WD1M mode.
  if (!isCurrentModeStub() &&
      (strncasecmp(cmdBuf, "TRIM", 4) == 0 || strncasecmp(cmdBuf, "STEER", 5) == 0 ||
       strcasecmp(cmdBuf, "TRIPRESET") == 0)) {
    if (strncasecmp(cmdBuf, "STEER", 5) == 0) {
      const char* digits = cmdBuf + 5;
      if (*digits >= '0' && *digits <= '9') {
        int val = atoi(digits);
        if (val < STEER_LIMIT_MIN) val = STEER_LIMIT_MIN;
        if (val > STEER_LIMIT_MAX) val = STEER_LIMIT_MAX;
        g_steerLimit = val;
        g_2wd1mHandler.setSteerLimit(g_steerLimit);
        g_2wd1mHandler.applyDrive(motor_, this);
        saveSteerLimit(g_steerLimit);
        snprintf(statusText_, STATUS_TEXT_LEN, "Steer limit set");
      }
    } else if (strncasecmp(cmdBuf, "TRIM", 4) == 0) {
      const char *digits = cmdBuf + 4;
      bool negative = false;
      if (*digits == '-' || *digits == '+') { negative = (*digits == '-'); ++digits; }
      if (*digits >= '0' && *digits <= '9') {
        int val = atoi(digits);
        if (negative) val = -val;
        if (val < -TRIM_RANGE) val = -TRIM_RANGE;
        if (val > TRIM_RANGE) val = TRIM_RANGE;
        driveTrim_ = static_cast<int16_t>(val);
        g_2wd1mHandler.setTrim(driveTrim_);
        g_2wd1mHandler.applyDrive(motor_, this);
        saveDriveTrim(driveTrim_);
        snprintf(statusText_, STATUS_TEXT_LEN, (val == 0) ? "Trim center" : "Trim set");
      }
    } else {
      g_2wd1mHandler.resetTrip();
      snprintf(statusText_, STATUS_TEXT_LEN, "Trip reset");
    }
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    sendState();
    return;
  }
  // Stop ('S') is always accepted (stopping is safe in every mode).
  const bool modeAcceptsDrive = registryFor(currentMode_).acceptsDrive;

  // D-2: 2WD1M-compat mode routes signed SPD/SERVO to the drive handler
  // BEFORE the absolute-speed parsing below (remote parity, see reference
  // Genum_SELF_BALANCE_CAR/2WD1M.cpp). v1.4.0: skipped in stub modes — a
  // coming-soon mode must not drive through the signed path either.
  if (registryFor(currentMode_).usesSignedSpd && !isCurrentModeStub()) {
    // T-29: Bluetooth transport drives 2WD1M only where the registry says so;
    // WIRE (WS/HTTP) is always allowed for a LIVE drive-capable mode.
    if ((src == CmdSource::WIRE || registryFor(currentMode_).acceptsBtDrive) &&
        g_2wd1mHandler.handleCommand(cmdBuf, motor_, speed_, this)) {
      lastCommandTimeMs_ = nowFn_();
      failsafeActive_ = false;
      readyDisplayed_ = false;
      return;
    }
  }

  if (cmdBuf[0] == '#') {
    // v1.4.0: '#<n>' speed set is refused in stub modes too.
    if (isCurrentModeStub()) {
      snprintf(statusText_, STATUS_TEXT_LEN, "COMING SOON");
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
      return;
    }
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    int val = atoi(cmdBuf + 1);
    if (val < static_cast<int>(MIN_SPEED)) val = MIN_SPEED;
    if (val > static_cast<int>(MAX_SPEED)) val = MAX_SPEED;
    speed_ = static_cast<uint16_t>(val);
    // T-13: persist the authoritative speed (debounced write).
    scheduleModeSpeedPersist();
    snprintf(statusText_, STATUS_TEXT_LEN, "Speed Update");
    uint32_t now = nowFn_();
    const unsigned long OLED_MIN_INTERVAL = 150;
    if (now - lastOledMs_ >= OLED_MIN_INTERVAL) {
      if (oled_ && strncmp(statusText_, lastOledStatus_, STATUS_TEXT_LEN) != 0) {
        oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
        strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
        lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
      }
      lastOledMs_ = now;
    }
    return;
  }

  if (strlen(cmdBuf) == 1) {
    char c = cmdBuf[0];
    if (c == 'F' || c == 'B' || c == 'L' || c == 'R' || c == 'S') {
      // W-13/T-17: drive letters are mode-scoped by registry declaration
      // (acceptsDrive). T-29 + 2026-09-15 (owner bug #1): the transport is
      // source-gated, NOT the mode: BLUETOOTH may drive only rows with
      // acceptsBtDrive (4WD4M — MAN is RF-transmitter-only); WIRE (WS/HTTP)
      // may drive any LIVE drive-capable mode, which fixed ESP_SER driving
      // over neither channel in v1.5.0. `S` (stop) is ALWAYS accepted —
      // stopping is safe in every mode. Rejected commands announce on the
      // OLED and do NOT reset the failsafe.
      const bool chanMayDrive = (src == CmdSource::WIRE) ||
                                registryFor(currentMode_).acceptsBtDrive;
      if (c != 'S' && (!modeAcceptsDrive || isCurrentModeStub() || !chanMayDrive)) {
        snprintf(statusText_, STATUS_TEXT_LEN, isCurrentModeStub() ? "COMING SOON" : "Cmd Ignored (mode)");
        if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
        return;
      }
      lastCommandTimeMs_ = nowFn_();
      failsafeActive_ = false;
      if (c == 'F') { if (motor_) motor_->drive(Action::FORWARD, speed_); snprintf(statusText_, STATUS_TEXT_LEN, "Forward"); }
      else if (c == 'B') { if (motor_) motor_->drive(Action::BACKWARD, speed_); snprintf(statusText_, STATUS_TEXT_LEN, "Backward"); }
      else if (c == 'L') { if (motor_) motor_->drive(Action::LEFT, speed_); snprintf(statusText_, STATUS_TEXT_LEN, "Left"); }
      else if (c == 'R') { if (motor_) motor_->drive(Action::RIGHT, speed_); snprintf(statusText_, STATUS_TEXT_LEN, "Right"); }
      else if (c == 'S') {
        if (motor_) motor_->drive(Action::STOP, 0);
        snprintf(statusText_, STATUS_TEXT_LEN, "Stopped");
        // Immediate OLED update, no throttle (W-3)
        if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
        return; // exit early so stop is applied instantly
      }

      const unsigned long OLED_MOVE_INTERVAL = 20;
      uint32_t now = nowFn_();
      if (now - lastOledMs_ >= OLED_MOVE_INTERVAL) {
        if (oled_ && strncmp(statusText_, lastOledStatus_, STATUS_TEXT_LEN) != 0) {
          oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
          strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
          lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
        }
        lastOledMs_ = now;
      }
      return;
    }
  }

  if (strncasecmp(cmdBuf, "SPD", 3) == 0) {
    // v1.4.0: stub modes take no speed changes (SPD0 keeps its safe-stop below).
    int stubProbe = atoi(cmdBuf + 3);
    if (stubProbe != 0 && isCurrentModeStub()) {
      snprintf(statusText_, STATUS_TEXT_LEN, "COMING SOON");
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
      return;
    }
    // Accepted command (speed set or safe-stop) → refresh the failsafe clock.
    lastCommandTimeMs_ = nowFn_();
    failsafeActive_ = false;
    readyDisplayed_ = false;
    int val = atoi(cmdBuf + 3);
    if (val == 0) {
      // Safe-stop from app/remote (SPD0): stop motors, KEEP the stored speed
      // (v2.0.2 semantics — do not clamp to MIN_SPEED and do not raise speed_).
      if (motor_) motor_->drive(Action::STOP, 0);
      snprintf(statusText_, STATUS_TEXT_LEN, "Stopped");
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
      return;
    }
    if (val < static_cast<int>(MIN_SPEED)) val = MIN_SPEED;
    if (val > static_cast<int>(MAX_SPEED)) val = MAX_SPEED;
    speed_ = static_cast<uint16_t>(val);
    // T-13: persist the authoritative speed (debounced write).
    scheduleModeSpeedPersist();
    snprintf(statusText_, STATUS_TEXT_LEN, "Speed %d", val);
    uint32_t now = nowFn_();
    const unsigned long OLED_MIN_INTERVAL = 150;
    if (now - lastOledMs_ >= OLED_MIN_INTERVAL) {
      if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
      lastOledMs_ = now;
    }
    return;
  }

  // F-21: bare mode tokens (app carProtocol.ts + remote MODE_CMDS[]). The
  // registry match makes unknown tokens show "Unknown mode:" (existing OLED
  // behavior) without eating the command path.
  setModeFromString(cmdBuf);
}

void ModeManager::sendState() {
  // v2: fan out to EVERY transport in EVERY mode — comm_ is the always-on
  // web transport (WS/HTTP) and auxComm_ is Bluetooth. (Donor mirrored BT
  // only inside SERVER mode; v2 has no mode-gated transport at all.)
  // 2026-12-01 (invariant 18): attempt BOTH transports unconditionally. The
  // old shape skipped a transport whose connected() was false and had a dead
  // `else` branch that sent to the web transport anyway — it read as "the app
  // was told" while nothing was written. A write to a closed socket costs one
  // failed call and is the only way a client that has just gone away can still
  // receive a final frame; the periodic tick only runs while something is live,
  // so this does not spray writes at an idle car.
  // 2026-12-14 (owner device test): the REPLY= is delivered to BOTH
  // transports before it is cleared. Clearing it on the first write meant
  // a reset confirmed over Bluetooth lost its FACTORY;CLEARED line here
  // (Wi-Fi writes first, even with nobody listening), so the app timed out
  // and reported "not confirmed" while the car had already wiped + rebooted.
  if (comm_) sendStateOn(*comm_);
  if (auxComm_ && auxComm_ != comm_) sendStateOn(*auxComm_);
  pendingReply_[0] = '\0';
}

void ModeManager::sendStateOn(CommInterface& comm) {
  crashRtcMark("state");
  char word[24];
  getStatusWord(word, sizeof(word));
  // T-19 (W-10): stub truth is announced on BOTH channels from the SAME
  // registry source: `;CAP=STUB` on STATE lines (Bluetooth consumers — the
  // hand-held remote, R-10) and `"stub":true` in the WS JSON (WiFi consumers
  // — app/site). The suffix retuned in v1.4.0 (iv); reinstated 2026-09-14 (v)
  // because the BT-only remote can never see WS JSON. Both read
  // registryFor(currentMode_).isStub() so they can never disagree.
  // D7 (U-68): sized so a full `REPLY=` (a complete saved-router list, up to
  // 191 bytes in pendingReply_) plus the fixed STATE fields and wifiKeys still
  // fit. At 248 a two-or-three-router list was truncated mid-answer, which is
  // now a WRONG answer rather than an ignored one. The Bluetooth link buffers
  // a line at a time, so a longer line is fine as long as the builder holds it.
  // U-102: grew again (448 -> 512) for the new telemetry keys (UP/HEAP/SIG/RSSI,
  // see the append below) — the previous worst case (~438 B) plus ~30 B would
  // have truncated the STATUS/wifi tail on a full REPLY.
  // U-R3 (1.3.2): + the restart record (RST/BC/CC/PH/LH below, up to ~56 B) so a
  // Bluetooth-only controller finally sees WHY the car reset — the same fields
  // /status has carried since U-95. wifiKeys grew 224 -> 288 to hold it.
  char buf[704];
  // R-12: STATE also carries the configured SSID (never the password) and the
  // AP fallback broadcast id so the remote's dashboard can show the car's
  // WiFi truth (the app gets the same via the WS JSON `ssid`/`ap`).
  // R-13: plus the car's LIVE reachable IP (`;IP=`), so the remote OLED and
  // the app deck show where to point a browser / WS even over pure WiFi.
  // Connections-Hub: plus the stable board id (`;ID=`), the fw:<id> profile
  // key source for WiFi-only cars (STATE:000000..FFFFFF hex).
  char wifiKeys[384] = "";
  // U-132 (2026-11-23): the canonical project id rides every STATE line, so a
  // Bluetooth-only consumer can group the device by project without ever seeing
  // the WS JSON. Static literal from Config.h - no escaping needed, and nothing
  // a phone sent is ever interpolated here.
  snprintf(wifiKeys, sizeof(wifiKeys), ";PROJ=%s", FW_PROJECT);
  // v2: WiFi truth (SSID / AP id / reachable IP) rides EVERY STATE line in
  // EVERY mode — the web layer is always-on and no longer SERVER-scoped.
  // (instanceForWs may be null pre-setup(); guarded.)
  {
    WebServerComm* ws = WebServerComm::instance();  // may be null pre-setup
    // U-70 (2026-10-02): SSID= is the network the car is ACTUALLY ON, not the
    // one it was asked to join. It used to be `storedSsid()`, which is written
    // the moment ROUTERS;USE stores the pair and BEFORE any association is
    // attempted - so a failed switch announced the new router while the car sat
    // on its own hotspot, and neither the remote nor the app could tell. The
    // target the user asked for still ships, as a SEPARATE field (WANT=) so a
    // switch in progress is visible and honest instead of being invisible.
    {
      // U-heap diet: char buffer instead of the String-by-value API - this
      // block runs on EVERY STATE tick (1.5 s) and every link event.
      char joined[33] = "";
      if (ws) ws->joinedSsid(joined, sizeof(joined));
      if (joined[0]) snprintf(wifiKeys + strlen(wifiKeys), sizeof(wifiKeys) - strlen(wifiKeys), ";SSID=%s", joined);
      const char* want = ws ? ws->storedSsid() : "";
      if (want[0] && strcmp(joined, want) != 0) snprintf(wifiKeys + strlen(wifiKeys), sizeof(wifiKeys) - strlen(wifiKeys), ";WANT=%s", want);
    }
    if (ws && ws->apBroadcastId()[0]) snprintf(wifiKeys + strlen(wifiKeys), sizeof(wifiKeys) - strlen(wifiKeys), ";AP=%s", ws->apBroadcastId());
    char ip[32] = "";
    if (ws) ws->currentIp(ip, sizeof(ip));
    if (ip[0]) snprintf(wifiKeys + strlen(wifiKeys), sizeof(wifiKeys) - strlen(wifiKeys), ";IP=%s", ip);
    if (ws) {
      char id[8] = "";
      WebServerComm::boardIdHex(id, sizeof(id));
      snprintf(wifiKeys + strlen(wifiKeys), sizeof(wifiKeys) - strlen(wifiKeys), ";ID=%s", id);
    }
  }
  // U-102 (2026-10-12): the STATE line now carries the car's LIVE telemetry
  // over BOTH links, so a Bluetooth-only controller (which never sees the WS
  // JSON) renders the same uptime/heap/signal the app shows on its top status
  // line. UP=/HEAP= are always present and meaningful; SIG=/RSSI= are STA truth
  // only (mirror of buildStatusJson: on the car's own AP there is no client
  // signal, so the app keeps those rows dashed). App half: carProtocol.ts.
  // U-R3 (1.3.2): + the persisted restart record — ;RST=<reason>;BC=<boots>;
  // CC=<crashes>;PH=<phase at that boot>;LH=<heap at that boot>. Same fields,
  // same meaning as the JSON's reset_reason/boot_count/crash_count/
  // last_crash_phase/last_crash_heap, so a car VIA BLUETOOTH reports WHY it
  // reset without this phone ever seeing the WS page. The phase strings are
  // firmware string LITERALS (crashLogPhase() call sites), never anything a
  // phone sent — mirrors the JSON escaping note in buildStatusJson.
  {
    const CrashInfo& ci = crashLogInfo();
    char tKeys[224] = "";
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";UP=%lu",
             static_cast<unsigned long>(millis()));
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";HEAP=%u",
             static_cast<unsigned int>(ESP.getFreeHeap()));
    if (WiFi.status() == WL_CONNECTED) {
      const int rssi = WiFi.RSSI();
      const int pct = map(constrain(rssi, -100, -50), -100, -50, 0, 100);
      snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";SIG=%d", pct);
      snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";RSSI=%d", rssi);
      // RSSI diagnostic: throttled serial log for diagnosing unstable Wi-Fi.
      static unsigned long lastRssiLogMs = 0;
      if (millis() - lastRssiLogMs >= 10000UL) {
        lastRssiLogMs = millis();
        FW_LOG("[RSSI] rssi=%d pct=%d heap=%u max=%u\n", rssi, pct,
               static_cast<unsigned>(ESP.getFreeHeap()),
               static_cast<unsigned>(ESP.getMaxAllocHeap()));
      }
    }
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";RST=%s", ci.label);
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";BC=%lu",
             static_cast<unsigned long>(ci.bootCount));
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";CC=%lu",
             static_cast<unsigned long>(ci.crashCount));
    if (ci.phase[0]) snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";PH=%s", ci.phase);
    snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";LH=%lu",
             static_cast<unsigned long>(ci.heapAtBoot));
    // U-105 (1.3.5): transport toggles + boot auto-join on every STATE line so a
    // Bluetooth-only remote/app can read the car's stored config without needing
    // a WS JSON round-trip. Mirrors the /status JSON fields.
    {
      WebServerComm* ws = WebServerComm::instance();
      if (ws) {
        snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";WIFI=%s",
                 ws->wifiEnabled() ? "ON" : "OFF");
        snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";BT=%s",
                 ws->btEnabled() ? "ON" : "OFF");
        snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";AUTOJOIN=%s",
                 ws->bootAutojoin() ? "ON" : "OFF");
        // U-117/U-118 (2026-10-20, owner: "the webpage toggle off button is
        // not working"): the web-page server state rides every STATE line too.
        // Until now only `/status` carried it (`page_on`), so a Bluetooth-only
        // app could never learn whether the car is serving its page and showed
        // an ASSUMED off after every (re)connect — a switch that reads wrong
        // reads broken. Absent on older firmware by definition (the key simply
        // is not there) and the app treats absence as "don't know", never OFF.
        // Same-commit app consumer: pageToggle.test.ts (genumsolutions-app).
        snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";PAGE=%s",
                 ws->pageServerIsOn() ? "ON" : "OFF");
        // P4 (2026-10-17, owner item F): the link-admission verdict rides every
        // STATE line too, so a Bluetooth-only app learns whether the car can host
        // a second link WITHOUT a WS round-trip. 0 = the car refused the second
        // link to keep the run-time alive (the incumbent link stays up); 1 = a
        // second link is (or could be) admitted. Absent on pre-1.3.13 firmware,
        // and the app reads ABSENCE as "capable" (F-88), never as a denial.
        snprintf(tKeys + strlen(tKeys), sizeof(tKeys) - strlen(tKeys), ";LINKCAP=%d",
                 ws->linkCapCode());
      }
    }
    strncat(wifiKeys, tKeys, sizeof(wifiKeys) - strlen(wifiKeys) - 1);
  }
  // v1.4.0: a queued provisioning reply (WIFICFG;STORED;… etc.) rides the
  // next STATE line as REPLY=<text> so it reaches the app over Bluetooth.
  if (pendingReply_[0] != '\0') {
    // 2026-12-13: ;STEER=<limit> rides every STATE line. The app already parses
    // a STEER key (carProtocol.ts telemetry) and the car's own page needs it to
    // keep its steering buttons inside the stored limit (10..60, default 30).
    // Without it both clients guessed, and a guess of 90 commanded a steering
    // angle this car never accepts.
    snprintf(buf, sizeof(buf), "STATE;MODE=%s;SPD=%d;STEER=%d;TRIM=%d;MAXSPD=%d;RAMP=%d;STATUS=%s%s%s;REPLY=%s\n",
             getModeToken(), static_cast<int>(speed_), g_steerLimit, getTrim(), maxSpeedCap_,
             (motor_ && motor_->isRampEnabled()) ? 1 : 0, word,
             registryFor(currentMode_).isStub() ? ";CAP=STUB" : "", wifiKeys, pendingReply_);
    // Cleared in sendState() after BOTH transports wrote (2026-12-14 fix).
  } else {
    snprintf(buf, sizeof(buf), "STATE;MODE=%s;SPD=%d;STEER=%d;TRIM=%d;MAXSPD=%d;RAMP=%d;STATUS=%s%s%s\n",
             getModeToken(), static_cast<int>(speed_), g_steerLimit, getTrim(), maxSpeedCap_,
             (motor_ && motor_->isRampEnabled()) ? 1 : 0, word,
             registryFor(currentMode_).isStub() ? ";CAP=STUB" : "", wifiKeys);
  }
  comm.write(buf, strlen(buf));

  // 2026-09-15 (owner matrix): broadcast the FULL per-mode availability map
  // on every STATE so the hand-held remote / app learn each mode's state
  // (LIVE/WIP/CS) for the CURRENTLY PAIRED car up front — ESP_SER (and any
  // WIP) becomes reachable immediately without waiting for car truth on each
  // token. Clients parse CAPS;TOKEN:STATE;... and mark non-LIVE modes.
  char caps[128];
  buildCapsMap(caps, sizeof(caps));
  snprintf(buf, sizeof(buf), "CAPS;%s\n", caps);
  comm.write(buf, strlen(buf));

  // T-49 (round-5): names-only saved-router sync — the hand-held remote's SW
  // saved-networks menu consumes this (never passwords; source of truth is the
  // car's NVS registry). Idempotent for the remote (its cache is change-guarded).
  if (WebServerComm::instance()) {
    char networks[200] = "";
    WebServerComm::instance()->buildNetworksLine(networks, sizeof(networks));
    if (networks[0]) {
      snprintf(buf, sizeof(buf), "%s\n", networks);
      comm.write(buf, strlen(buf));
    }
    // D3 (U-68): the car-side nearby-network scan, as its own line — the
    // Bluetooth encoding, exactly as `SCAN;<ssid>,<rssi>,<open>;…` / `SCAN;NONE`.
    // The WS JSON carries the same data as `"scan":[…]`, so one app parser
    // serves both links (F-66). `SCAN;NONE` when there is nothing to show, so
    // the app can tell "scanned, found none" from "never scanned".
    char scan[320] = "";
    WebServerComm::instance()->buildScanLine(scan, sizeof(scan));
    if (scan[0]) {
      snprintf(buf, sizeof(buf), "%s\n", scan);
      comm.write(buf, strlen(buf));
    }
  }
}

void ModeManager::setStatusText(const char* s) {
  if (!s) return;
  if (currentMode_ == Mode::AUTO) {
    // AUTO shows the live tilt angle + PID extras, not drive status text.
    if (oled_) buildAutoExtraAndDraw();
    return;
  }
  strncpy(statusText_, s, STATUS_TEXT_LEN - 1);
  statusText_[STATUS_TEXT_LEN - 1] = '\0';
  // Throttled OLED redraw (same cadence as drive-command updates).
  uint32_t now = nowFn_();
  if (oled_ && strncmp(statusText_, lastOledStatus_, STATUS_TEXT_LEN) != 0 &&
      (now - lastOledMs_ >= 20)) {
    oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
    lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
    lastOledMs_ = now;
  }
}

void ModeManager::getStatusWord(char* buf, size_t bufLen) const {
  whitelistedStatus(statusText_, buf, bufLen);
}

void ModeManager::checkFailsafe() {
  uint32_t now = nowFn_();
  bool connectedNow = isConnectedNow();

  if (connectedNow != lastConnected_) {
    lastConnected_ = connectedNow;
    failsafeActive_ = false;
    readyDisplayed_ = false;
    lastCommandTimeMs_ = now;
    if (currentMode_ == Mode::M2WD1M) steeringServo_.center();
    if (!connectedNow) {
      // T3 (2026-11-26 device round): the link is GONE. Safety was already
      // covered by the 2 s failsafe; this is the state/presentation half —
      // drop the holds and repaint idle now, in this tick, from the car's
      // defaults rather than the last throttle the app sent.
      //
      // 2026-12-01 (invariant 18): one honest final frame BEFORE the state is
      // cleared, so a socket that is still half-open learns the car is gone
      // instead of waiting for a timeout the app may never apply.
      sendState();
      onLinkLost();
      return;
    }
    // T-46 (round-4): dedupe the edge frame — skip the redraw when the
    // new message matches the last shown status, so rapid Reconnected /
    // Disconnected chattering during BT settling no longer floods the OLED.
    snprintf(statusText_, STATUS_TEXT_LEN, "Reconnected");
    if (strcmp(statusText_, lastOledStatus_) != 0 && oled_) {
      oled_->draw(statusText_, speed_, connectedNow, modeToString(currentMode_), extraInfo_);
      strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
      lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
      lastOledMs_ = now;
    }
    return;
  }
  if (readyDisplayed_) return;

  if (!failsafeActive_ && !registryFor(currentMode_).runsAutonomous &&
      (now - lastCommandTimeMs_ > FAILSAFE_TIMEOUT_MS)) {
    if (motor_) motor_->drive(Action::STOP, 0);
    if (currentMode_ == Mode::M2WD1M) steeringServo_.center();
    snprintf(statusText_, STATUS_TEXT_LEN, "Failsafe Stop");
    if (oled_) oled_->draw(statusText_, 0, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    failsafeActive_ = true;
    failsafeStartMs_ = now;
    FW_LOG_VERBOSE("Free heap (Failsafe Stop): %d\n", static_cast<int>(ESP.getFreeHeap()));
    return;
  }
  if (failsafeActive_ && (now - failsafeStartMs_ > 1500)) {
    failsafeActive_ = false;
    // T-27: parked modes show ONLY "COMING SOON" in the body — the top bar
    // already carries the mode name, and the old "(stub)" suffix is gone.
    if (isCurrentModeStub()) {
      if (oled_) oled_->draw("COMING SOON", 0, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    } else {
      snprintf(statusText_, STATUS_TEXT_LEN, " !!! Ready !!! ");
      if (oled_) oled_->draw(statusText_, 0, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    }
    readyDisplayed_ = true;
  }
}

static size_t readLineFromComm(CommInterface* c, char* buf, size_t bufLen, unsigned long timeoutMs = 20) {
  if (!c || !buf || bufLen == 0) return 0;
  size_t idx = 0;
  unsigned long start = millis();
  while (millis() - start < timeoutMs && idx < bufLen - 1) {
    if (c->available()) {
      int ch = c->read();
      if (ch < 0) continue;
      if (ch == '\r') continue;
      if (ch == '\n') break;
      buf[idx++] = static_cast<char>(ch);
    } else {
      yield();
    }
  }
  buf[idx] = '\0';
  trimWhitespace(buf);
  return idx;
}

void ModeManager::run() {
  char cmdBuf[128];

  // T-13: flush any pending debounced NVS persist (mode + speed) when due.
  flushModeSpeedPersistIfDue();

  // U-132: advance the motor soft-start / reversal dead-time state machine.
  // Non-blocking by construction (millis() comparisons only), so neither the
  // command drain below nor the failsafe read is delayed by a ramp.
  if (motor_) motor_->update();

  // 3.0.8: walk any rate-limited steering toward its target. Serviced on every
  // pass, not just on a command, so the horn still finishes its move after the
  // stick returns to centre — and at low motor demand this applies at once.
  serviceSteering();

  // Single command path (F-20b): both channels go through handleCommand().
  // 4.0.3: Bluetooth lines are assembled without blocking. The old code used
  // readLineFromComm() with a 20 ms timeout and treated the timeout as the end
  // of a line: when a SPP packet split "SERVO150\n" into two reads, the first
  // piece became "SERVO15" (ignored) and the rest a second ignored line, so
  // steering commands were lost and the horn sat at its last angle. Each
  // partial read also stalled loop() for 20 ms. Bytes now collect in
  // auxLineBuf_ until '\n' arrives, then the complete line is dispatched once.
  if (auxComm_ != nullptr && auxComm_ != comm_) {
    if (!auxComm_->connected() || (auxLineLen_ > 0 && !auxComm_->available() && (millis() - lastCommandTimeMs_) > 1500u)) {
      // Link down or a stale half line: drop the leftover bytes so the next
      // command starts clean instead of joining old and new fragments.
      auxLineLen_ = 0;
    }
    int budget = 256;  // max bytes read per pass, keeps loop() responsive
    while (auxComm_->available() && budget-- > 0) {
      int ch = auxComm_->read();
      if (ch < 0) break;
      if (ch == '\r') continue;
      if (ch == '\n') {
        auxLineBuf_[auxLineLen_] = '\0';
        trimWhitespace(auxLineBuf_);
        if (auxLineLen_ > 0) {
          // Field debug: log the command TOKEN only (never the password tail),
          // and skip single-character drive frames so the log stays readable.
          if (!(auxLineLen_ == 1 && strchr("FBLRS", auxLineBuf_[0]))) {
            char tok[32];
            size_t ti = 0;
            while (auxLineBuf_[ti] && auxLineBuf_[ti] != ';' && ti < sizeof(tok) - 1) {
              tok[ti] = auxLineBuf_[ti];
              ++ti;
            }
            tok[ti] = '\0';
            Serial.printf("[BT] RX token=%s len=%u\n", tok,
                          static_cast<unsigned>(auxLineLen_));
          }
          handleCommand(auxLineBuf_);
        }
        auxLineLen_ = 0;
      } else if (auxLineLen_ < AUX_LINE_LEN - 1) {
        auxLineBuf_[auxLineLen_++] = static_cast<char>(ch);
      } else {
        auxLineLen_ = 0;  // overlong garbage: resync at the next newline
      }
    }
  } else {
    auxLineLen_ = 0;
  }

  if (comm_ != nullptr && comm_ != auxComm_) {
    // 2026-12-18: drain every queued web line in one pass (bounded by the
    // 8-slot queue) instead of ONE line per pass. A single line per pass made
    // 30 ms steering updates wait behind older lines, so the horn lagged and
    // moved in steps. Stop/SPD0 still run first-in-line order, so safety holds.
    for (int drain = 0; drain < 8 && comm_->available(); ++drain) {
      size_t n = readLineFromComm(comm_, cmdBuf, sizeof(cmdBuf), 20);
      // v2: comm_ is the always-on web transport - queued lines are WIRE-sourced.
      // U-88: the WS and HTTP handlers queue ONLY (no live dispatch), so this
      // drain is the single dispatch point for every web line; handleCommand()
      // here is what makes it run, with consistent source truth.
      if (n == 0) break;
      handleCommand(cmdBuf, CmdSource::WIRE);
    }
  }

  // F-22: periodic STATE broadcast keeps the remote's mode/speed mirror fresh
  // (prevents the remote's stale-telemetry safe-stop while connected).
  // v2: the tick fires when EITHER transport is live — the app can sit on a
  // WebSocket to the car's own AP while the BT remote is also connected.
  bool anyConnected = (comm_ != nullptr && comm_->connected()) ||
                      (auxComm_ != nullptr && auxComm_->connected());

  // v1.0.1 (owner OLED directive): refresh the Link/Type context every loop
  // (cheap; the OLED change-gates on the string so no repaint storms).
  pushLinkInfo();
  // U-107 (owner 2026-10-13): keep the OLED's last-two-rows rule in step with
  // the U-105 transport toggles (change-gated internally).
  pushTransportToggles();
  // U-107c: hide connection-method rows when one link is active (exclusive mode).
  pushExclusiveMode();
  // U-107b (owner 2026-10-14): drive the frame/name-vs-IP rotation on its own
  // clock. Without this the phases only advanced inside a content-changing
  // draw() — and an idle car never changes content, so the alternation froze on
  // whichever frame was showing. Cheap: tick() repaints only when the visible
  // frame actually flips (~2x/s), not every loop.
  if (oled_) oled_->tick();
  if (anyConnected) {
    uint32_t now = nowFn_();
    if (now - lastStateMs_ >= STATE_INTERVAL_MS) {
      sendState();
      lastStateMs_ = now;
    }
  }

  checkFailsafe();

  // Auto params debounced persistence (AUTO PID/offset).
  flushPendingPersistIfDue();

  // ---- AUTO mode: run the balance controller + telemetry + live OLED ----
  if (currentMode_ == Mode::AUTO && autoControl_ != nullptr) {
    autoControl_->run();
    esp_task_wdt_reset();

    uint32_t now = nowFn_();
    const uint32_t BT_TELEM_MS = TELEMETRY_INTERVAL_MS;
    if (now - lastBtMs_ >= BT_TELEM_MS) {
      lastBtMs_ = now;
      float angle = autoControl_->getTiltAngle();
      float kp = 0.0f, ki = 0.0f, kd = 0.0f;
      autoControl_->getPIDGains(kp, ki, kd);
      float off = autoControl_->getImuOffset();
      int outVal = autoControl_->getLastOut();
      if (outVal < 0) outVal = 0;
      char telMsg[160];
      snprintf(telMsg, sizeof(telMsg),
               "TEL;Kp:%.2f;Ki:%.2f;Kd:%.2f;OUT:%03d;OFF:%+.2f;ANGLE:%+.2f\n",
               kp, ki, kd, outVal, off, angle);
      if (comm_ && comm_->connected()) comm_->write(telMsg, strlen(telMsg));
      if (auxComm_ && auxComm_ != comm_ && auxComm_->connected()) auxComm_->write(telMsg, strlen(telMsg));
    }

    uint32_t nowO = nowFn_();
    const unsigned long OLED_AUTO_INTERVAL = 80;
    if (nowO - lastOledMs_ >= OLED_AUTO_INTERVAL) {
      lastOledMs_ = nowO;
      composeAutoFrame();
      if (oled_ && (strcmp(statusText_, lastOledStatus_) != 0 ||
                    strcmp(extraInfo_, lastOledExtra_) != 0)) {
        oled_->draw(statusText_, getSpeed(), isConnectedNow(), getModeString(), extraInfo_);
        strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
        lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
        strncpy(lastOledExtra_, extraInfo_, EXTRA_INFO_LEN - 1);
        lastOledExtra_[EXTRA_INFO_LEN - 1] = '\0';
      }
    }
  }
}

bool ModeManager::isConnectedNow() const {
  // v2: "connected" = ANY transport link up — Bluetooth (auxComm_) or the
  // always-on web transport (comm_: joined STA network OR a live WS client).
  // Mode-independent by design: the web layer is not a mode anymore.
  if (auxComm_ && auxComm_ != comm_ && auxComm_->connected()) return true;
  return comm_ ? comm_->connected() : false;
}

void ModeManager::resetFailsafe() {
  failsafeActive_ = false;
  readyDisplayed_ = false;
  lastCommandTimeMs_ = nowFn_();
}

// T3/T10 (2026-11-26 device round): the ONE definition of "back to boot
// defaults" for held DRIVE state. onLinkLost() and factoryResetState() both
// call this, so "the app went away" and "the user wiped the car" can never
// disagree about what a default is.
//
// `driveTrim_` is deliberately NOT cleared here: trim is persisted CALIBRATION
// (T9 requires it to survive a power cycle), not a value the last command was
// holding. Zeroing it on every link drop would show one trim during the
// session and another after the next boot. Only the factory wipe clears it.
void ModeManager::resetHeldDriveState() {
  speed_ = static_cast<uint16_t>(MIN_SPEED);
  if (currentMode_ == Mode::M2WD1M) steeringServo_.center();
  // T3 acceptance: the drive stops in the SAME loop as the link loss, not 2 s
  // later on the failsafe. Same exemption as the failsafe itself — an
  // autonomous mode is supposed to keep running with nobody attached.
  if (motor_ && !registryFor(currentMode_).runsAutonomous) motor_->drive(Action::STOP, 0);
  failsafeActive_ = false;
  readyDisplayed_ = false;
  lastCommandTimeMs_ = nowFn_();
}

void ModeManager::onLinkLost() {
  // Safe-stop the motors, but KEEP speed_ (4WD4M 3.0.15, ported). Resetting it
  // here made the app come back at MIN_SPEED after every disconnect, and the
  // pending NVS flush then saved that minimum over the speed the user set.
  if (motor_ && !registryFor(currentMode_).runsAutonomous) {
    motor_->drive(Action::STOP, 0);
  }
  failsafeActive_ = false;
  readyDisplayed_ = false;
  lastCommandTimeMs_ = nowFn_();
  flushModeSpeedPersistNow();
  snprintf(statusText_, STATUS_TEXT_LEN, "Disconnected");
  // T3: repaint in THIS tick, and do NOT gate it on hasWsClients() — the
  // client that would have rendered the next 1 s broadcast is gone by
  // definition, which is precisely why the panel used to freeze on the last
  // throttle. No T-46 dedupe here: a true->false edge always differs from the
  // frame before it, so there is nothing to dedupe against.
  if (oled_) {
    oled_->draw(statusText_, speed_, false, modeToString(currentMode_), extraInfo_);
    strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
    lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
    lastOledMs_ = nowFn_();
  }
}

void ModeManager::factoryResetState() {
  // T10: FACTORY;RESET has already erased `botcfg`. The RAM copies of the
  // persisted settings must follow in the same tick, or the running session
  // keeps reporting — and showing — exactly what was just wiped, and the mode
  // it was in survives as if the reset had not happened.
  resetHeldDriveState();
  driveTrim_ = 0;
  g_2wd1mHandler.setTrim(0);
  g_steerLimit = STEER_LIMIT_DEFAULT;
  g_2wd1mHandler.setSteerLimit(g_steerLimit);
  maxSpeedCap_ = 255;
  if (motor_) motor_->setRampEnabled(false);
  // The mode too: with no stored mode, applyBootState() keeps the compile-time
  // default, so a wipe must land there rather than on whatever was live.
  currentMode_ = Mode::M2WD1M;
  steeringServo_.center();
  snprintf(statusText_, STATUS_TEXT_LEN, "Ready");
  if (oled_) {
    oled_->setModeContext(getModeToken(),
                          registryFor(currentMode_).isStub(),
                          registryFor(currentMode_).avail == ModeAvail::WIP,
                          registryFor(currentMode_).acceptsDrive);
    oled_->draw(statusText_, speed_, isConnectedNow(),
                modeToString(currentMode_), extraInfo_);
  }
  strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
  lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
  lastOledMs_ = nowFn_();
}

// T-13: debounced NVS persistence of the authoritative mode + speed. The
// write itself is cheap and rare (once per change, 1 s debounce); scheduling
// happens on every accepted mode/speed change, flushing once per loop.
void ModeManager::scheduleModeSpeedPersist() {
  pendingModeSpeedSave_ = true;
  modeSpeedSaveMs_ = nowFn_();
}

void ModeManager::flushModeSpeedPersistIfDue() {
  if (!pendingModeSpeedSave_) return;
  uint32_t now = nowFn_();
  if (now - modeSpeedSaveMs_ >= MODE_SPEED_SAVE_DEBOUNCE_MS) {
    saveBootState(static_cast<uint8_t>(currentMode_), speed_);
    pendingModeSpeedSave_ = false;
    modeSpeedSaveMs_ = now;
  }
}

// Commit a pending mode/speed NOW (STOP / link loss). The 1 s debounce exists
// to coalesce slider drags; without this a quick power cycle right after a
// speed change could restore the old value (4WD4M 3.0.15, ported).
void ModeManager::flushModeSpeedPersistNow() {
  if (!pendingModeSpeedSave_) return;
  saveBootState(static_cast<uint8_t>(currentMode_), speed_);
  pendingModeSpeedSave_ = false;
  modeSpeedSaveMs_ = nowFn_();
}

// T-13: applies the persisted boot state (last mode + speed) with the same
// entry side effects as setMode(). Must run from setup(): NVS (Preferences)
// is only usable after nvs_flash_init(), which the Arduino core performs
// right before setup() — NOT at global-ctor time. Mirrors the
// Genum_2WD1M_CAR / Genum_SELF_BALANCE_CAR reference.
// 3.0.7: does NOT attach or energise the steering servo. beginSteeringServo()
// runs later in setup(), once the Wi-Fi/BT bring-up has settled.
void ModeManager::applyBootState() {
  uint8_t bootMode = 0xFF;
  uint16_t bootSpeed = 0xFFFF;
  if (loadBootState(bootMode, bootSpeed)) {
    // v2: only restore modes that are still LIVE. A retired (CS) or
    // in-progress (WIP) restored mode — e.g. ESP_SER from donor-firmware NVS on
    // the refit testbed — would boot the car into a COMING SOON frame; keep
    // 4WD4M instead.
    if (bootMode < MODE_COUNT &&
        registryFor(static_cast<Mode>(bootMode)).avail == ModeAvail::LIVE &&
        static_cast<Mode>(bootMode) != Mode::AUTO) {
      // Balance Bot: never auto-boot into AUTO (motors drive at power-on while
      // the bot may be lying over, and the AUTO loop starves link handling).
      // Start in 2WD1M; the user switches to AUTO from the app/remote.
      currentMode_ = static_cast<Mode>(bootMode);
      FW_LOG("[BOOT] Restored mode=%s\n", modeToString(currentMode_));
    } else if (bootMode < MODE_COUNT && static_cast<Mode>(bootMode) == Mode::AUTO) {
      FW_LOG("[BOOT] Restored mode=AUTO ignored - starting in 2WD1M.\n");
    } else if (bootMode < MODE_COUNT) {
      // Reachable whenever the stored mode is a valid registry row that is not
      // LIVE (WIP/CS) — the case the branch above used to swallow.
      FW_LOG("[BOOT] Restored mode=%s is not LIVE in v2 - keeping 2WD1M.\n",
             registryFor(static_cast<Mode>(bootMode)).token);
    } else {
      FW_LOG("[BOOT] Stored mode %u out of range - keeping 2WD1M.\n",
             static_cast<unsigned>(bootMode));
    }
    if (bootSpeed >= static_cast<uint16_t>(MIN_SPEED) && bootSpeed <= static_cast<uint16_t>(MAX_SPEED)) {
      speed_ = bootSpeed;
      FW_LOG("[BOOT] Restored speed=%u\n", (unsigned)speed_);
    }
  } else {
    FW_LOG("[BOOT] No boot state found; keeping defaults (2WD1M / MIN_SPEED).\n");
  }
  FW_LOG("[BOOT] FW_VERSION=%s\n", FW_VERSION);

  if (motor_) motor_->drive(Action::STOP, 0);

  failsafeActive_ = false;
  readyDisplayed_ = false;
  lastCommandTimeMs_ = nowFn_();

  // R-20: persisted trim/steer limit (loaded before the servo attaches).
  {
    int16_t t = 0;
    if (loadDriveTrim(t)) { driveTrim_ = t; g_2wd1mHandler.setTrim(driveTrim_); }
  }
  {
    int lim = 0;
    if (loadSteerLimit(lim)) { g_steerLimit = lim; g_2wd1mHandler.setSteerLimit(g_steerLimit); }
    else { g_2wd1mHandler.setSteerLimit(g_steerLimit); }
  }
  {
    int cap = 0;
    bool loaded = loadMaxSpeedCap(cap);
    if (loaded) { maxSpeedCap_ = cap; }
    Serial.printf("[BOOT] maxSpeedCap=%d (loaded=%d)\n", maxSpeedCap_, loaded ? 1 : 0);
  }
  {
    bool r = false;  // 4.0.4: instant drive by default; RAMP;ON opts in
    bool loaded = loadRampEnabled(r);
    if (loaded) { if (motor_) motor_->setRampEnabled(r); }
    Serial.printf("[BOOT] ramp=%d (loaded=%d)\n", (motor_ && motor_->isRampEnabled()) ? 1 : 0, loaded ? 1 : 0);
  }

  // AUTO boot restore (ported from old Genum_SELF_BALANCE_CAR): load persisted
  // PID/offset into the controller when the restored mode is AUTO.
  if (autoControl_) {
    if (currentMode_ == Mode::AUTO) {
      PersistedParams persisted;
      if (paramsLoad(persisted)) {
        autoControl_->applyReceivedTelemetry(persisted, false);
        autoControl_->setPID(persisted.kp, persisted.ki, persisted.kd, false);
        autoControl_->setImuOffset(persisted.off);
        currentTelemetry_.hasKp = true; currentTelemetry_.kp = persisted.kp;
        currentTelemetry_.hasKi = true; currentTelemetry_.ki = persisted.ki;
        currentTelemetry_.hasKd = true; currentTelemetry_.kd = persisted.kd;
        currentTelemetry_.hasOff = true; currentTelemetry_.off = persisted.off;
        if (persisted.lastOut >= 0) { currentTelemetry_.hasOut = true; currentTelemetry_.out = persisted.lastOut; }
      } else {
        FW_LOG("[BOOT] No persisted AUTO params found; using defaults\n");
      }
    }
    autoControl_->resetFall();
  }
  if (currentMode_ != Mode::AUTO) {
    strncpy(extraInfo_, netInfo_, EXTRA_INFO_LEN - 1);
    extraInfo_[EXTRA_INFO_LEN - 1] = '\0';
  }

  // T-18 parity: push registry truth to the OLED (token + capability flags),
  // then one immediate frame so the restored mode renders on boot.
  snprintf(statusText_, STATUS_TEXT_LEN, "Ready");
  if (currentMode_ == Mode::AUTO && autoControl_) composeAutoFrame();
  if (oled_) {
    oled_->setModeContext(getModeToken(),
                          registryFor(currentMode_).isStub(),
                          registryFor(currentMode_).avail == ModeAvail::WIP,
                          registryFor(currentMode_).acceptsDrive);
    oled_->draw(statusText_, speed_, isConnectedNow(),
                modeToString(currentMode_), extraInfo_);
  }
  strncpy(lastOledStatus_, statusText_, STATUS_TEXT_LEN - 1);
  lastOledStatus_[STATUS_TEXT_LEN - 1] = '\0';
  strncpy(lastOledExtra_, extraInfo_, EXTRA_INFO_LEN - 1);
  lastOledExtra_[EXTRA_INFO_LEN - 1] = '\0';
  lastOledMs_ = nowFn_();
}

// 3.0.7 boot power margin: attach + centre the servo only after the radios
// have settled. commandSteering() before this point only caches an angle
// (driveAngle() returns while unattached) and the bridge is still unbegun, so
// an early command cannot pulse the servo or move the car.
void ModeManager::beginSteeringServo() {
  steeringServo_.begin();
}

void ModeManager::setSpeed(int newSpeed) {
  if (newSpeed < static_cast<int>(MIN_SPEED)) newSpeed = MIN_SPEED;
  if (newSpeed > static_cast<int>(MAX_SPEED)) newSpeed = MAX_SPEED;
  speed_ = static_cast<uint16_t>(newSpeed);
  // T-13: persist the authoritative speed (debounced write).
  scheduleModeSpeedPersist();
  snprintf(statusText_, STATUS_TEXT_LEN, "Speed set %d", newSpeed);
  uint32_t now = nowFn_();
  const unsigned long OLED_MIN_INTERVAL = 150;
  if (now - lastOledMs_ >= OLED_MIN_INTERVAL) {
    if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
    lastOledMs_ = now;
  }
}

// Accept canonical registry tokens first (parity with the remote's
// MODE_CMDS[]), then web-page/legacy aliases (F-20c).
int ModeManager::getTrim() const {
  return g_2wd1mHandler.getTrim();
}

int ModeManager::getSteerLimit() const {
  return g_steerLimit;
}

void ModeManager::setModeFromString(const char* modeStr) {
  if (!modeStr) return;

  for (int i = 0; i < MODE_COUNT; ++i) {
    if (strcasecmp(modeStr, MODE_REGISTRY[i].token) == 0) {
      FW_LOG("[MODE] token='%s' accepted -> %s\n", modeStr, MODE_REGISTRY[i].token);
      setMode(MODE_REGISTRY[i].mode);
      return;
    }
  }

  // X-8 permanent legacy alias: pre-v1.5.0 controllers send "BT" for the
  // drive mode. Receivers accept both tokens forever; senders emit "2WD1M".
  if (strcasecmp(modeStr, "BT") == 0 || strcasecmp(modeStr, "BLUETOOTH") == 0) {
    setMode(Mode::M2WD1M);
    return;
  }

  if (strcasecmp(modeStr, "MANUAL") == 0) {
    setMode(Mode::MANUAL);
    return;
  }

  // Unknown mode: show on OLED. U-79: ESP_SER / ESP_CLI (and their
  // ESP_SERVER/ESP_CLIENT aliases) now land here — an explicit NACK instead
  // of silently booting a dead COMING SOON mode.
  snprintf(statusText_, STATUS_TEXT_LEN, "Unknown mode: %s", modeStr);
  if (oled_) oled_->draw(statusText_, speed_, isConnectedNow(), modeToString(currentMode_), extraInfo_);
  // R-4: explicit fleet NACK so the hand-held remote / app surface
  // "Not supported by car" instead of a silent no-op (mixed-pair case:
  // e.g. new remote sending the renamed 4WD4M token to a legacy car).
  //
  // U-81: fan it out over EVERY connected transport, the same way sendState()
  // does (ModeManager.cpp:459-468). It used to go to `comm_` only, behind a
  // `comm_->connected()` guard — so a token that arrived over BLUETOOTH was
  // refused in silence whenever the web transport had no client, and the user
  // watched the app show the wrong mode for MODE_CHANGE_GRACE_MS and then snap
  // back with no message. The refusal must reach the link that sent the token.
  {
    char nack[96];
    snprintf(nack, sizeof(nack), "NACK;E=UNKNOWN_MODE;ARG=%s\n", modeStr);
    if (comm_ && comm_->connected()) comm_->write(nack, strlen(nack));
    if (auxComm_ && auxComm_ != comm_ && auxComm_->connected())
      auxComm_->write(nack, strlen(nack));
  }
}
