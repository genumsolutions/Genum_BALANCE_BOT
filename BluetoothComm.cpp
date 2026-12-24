// =====================================================================
// Genum_BALANCE_BOT — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: BluetoothComm.cpp — Bluetooth SPP transport: begin/restart (T-7b),
//       tolerant read, write/send, connected
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================

#include "BluetoothComm.h"
#include "Config.h"
#include "CrashLog.h"   // U-106: crash-TIME breadcrumbs on the BT hot paths
#if ESP_ARDUINO_VERSION_MAJOR >= 4
#include "esp32-hal-bt.h"  // btStarted()/btStartMode(): the core-4.x classic-only diet
#endif

bool BluetoothComm::begin() {
  // Advertised name comes from BT_SPP_NAME (Config.h, ONE source) — since
  // U-110 it is "Balance Bot", matching the OLED frame and the app. Keep in sync
  // with CATALOG.md.
  // U-79: idempotent — the transport power policy stops/starts this at will.
  TRANSPORT_POWER_ENTER_CRITICAL();
  bool alreadyStarted = started_;
  TRANSPORT_POWER_EXIT_CRITICAL();
  if (alreadyStarted) return true;
  // U-111 (owner 2026-10-14: "it appears but doesn't pair"): configure pairing
  // SECURITY here, because both settings are read once, inside
  // BluetoothSerial::_init_bt(), and are silently ignored afterwards.
  //
  // THE DEFECT. The Arduino BluetoothSerial default is `_enableSSP = false` and
  // `_pin_code_len = 0`, and this firmware changed neither. Pairing therefore
  // ran as LEGACY pairing, where the car answers Android's PIN request with that
  // ZERO-LENGTH PIN (BluetoothSerial.cpp: `esp_bt_gap_pin_reply(bda, true, 0,
  // NULL)`). Authentication could never succeed: the phone listed the car (the
  // radio was discoverable and connectable) and then failed the bond on every
  // attempt. That is the whole symptom — the car was never "not advertising", it
  // was advertising a pairing it was guaranteed to lose.
  //
  // enableSSP(false, false) selects IO capability NONE = SSP "Just Works": the
  // phone bonds with no PIN and no on-car confirmation, which is the only sane
  // choice for a car with no keypad. The library's bare enableSSP() would instead
  // advertise IO capability IO (both input and output), which REQUIRES the sketch
  // to answer the numeric-comparison callback — with no callback registered it
  // actively REFUSES the bond (BluetoothSerial.cpp CFM_REQ), so it is
  // deliberately not used here.
  //
  // setPin("1234") is the belt-and-braces legacy path: a remote that initiates
  // LEGACY pairing still gets the documented PIN instead of an empty one. It is
  // inert while SSP negotiates.
  SerialBT.enableSSP(false, false);

#if ESP_ARDUINO_VERSION_MAJOR >= 4
  // Core 4.x dropped setPin()'s length argument; it measures the string itself.
  SerialBT.setPin("1234");

#else
  SerialBT.setPin("1234", 4);

#endif
  // P4 (issue 6) — the heap diet, step 1: bring the radio up CLASSIC-BT ONLY.
  //
  // BluetoothSerial::begin()'s third argument is `disableBLE`, and it DEFAULTS
  // TO FALSE (BluetoothSerial.h:43), so the bare `begin(name)` this used to call
  // ran the controller in BTDM mode — BLE *and* classic — allocating BLE
  // controller + host memory that this car never touches (it speaks Classic SPP
  // only; the app's BLE path is an explicit placeholder). disableBLE=true asks
  // for ESP_BT_MODE_CLASSIC_BT, and core 3.3.12 releases the BLE half for us:
  // btStartMode() calls btMemRelease(BT_MODE_BLE) before esp_bt_controller_init()
  // (esp32-hal-bt.c). That reclaim is the largest single piece of the ~100 KB
  // collapse issue 6 describes; the E1 waterfall below still reports whatever BT
  // cost remains, so the diet stays measured rather than assumed.
  //
  // REVISION (core 4.0.0, 2026-11-20): the paragraph above is the 3.x story,
  // where begin()'s third argument WAS the diet. 4.x removed that argument (see
  // the guarded call below); the same ESP_BT_MODE_CLASSIC_BT state is reached by
  // starting the controller classic-only before the host adopts it.
  //
  // SerialBT.begin() can take time - do it outside critical section
  crashRtcMark("bt-begin");

#if ESP_ARDUINO_VERSION_MAJOR >= 4
  // Core 4.x — the classic-only diet, second form, and the one the field needs.
  //
  // 4.x REWROTE BluetoothSerial: begin() no longer takes `disableBLE` and always
  // starts the controller in the BUILD-TIME mode. This prebuilt core is
  // CONFIG_BTDM_CONTROLLER_MODE_BTDM, so BLE controller + host memory this
  // SPP-only car never uses is allocated again and cannot be narrowed from
  // begin(). Starting the controller classic-only FIRST — the same
  // btStartMode(ESP_BT_MODE_CLASSIC_BT) that 3.x's begin(name, false, true)
  // ended up calling — releases the BLE half BEFORE esp_bt_controller_init(),
  // and btBluedroidHostAcquire() then adopts that already-running controller.
  //
  // This is not cosmetic: without it BT bring-up costs ~36 kB more, free heap
  // lands in the 13-18 kB zone the rest of this firmware treats as critical,
  // and the car looks connected while loop() and the WS pump do nothing.
  if (!btStarted() && !btStartMode(BT_MODE_CLASSIC_BT)) {
    Serial.println("[BT] WARN: classic-only start refused - continuing in the "
                   "core's BTDM mode (heap will be short)");
  }
  BTStatus status = SerialBT.begin(BT_SPP_NAME, false);
  bool success = static_cast<bool>(status);

#else
  bool success = SerialBT.begin(BT_SPP_NAME, false, true);

#endif
  TRANSPORT_POWER_ENTER_CRITICAL();
  started_ = success;
  if (started_) {
    lastActivityMs = millis();
    // 2026-12-01: a fresh start is not a fresh attachment. The progress window
    // opens when a client actually appears (see connected()).
    lastProgressMs_ = millis();
    txSinceAttach_ = false;
    rxSinceAttach_ = false;
    attached_ = false;
  }
  TRANSPORT_POWER_EXIT_CRITICAL();
  if (started_) {
    Serial.printf("[BT] advertising name=%s (heap=%u)\n", BT_SPP_NAME,
                  static_cast<unsigned>(ESP.getFreeHeap()));
  } else {
    Serial.printf("[BT] WARN: advertising start FAILED (heap=%u)\n",
                  static_cast<unsigned>(ESP.getFreeHeap()));
  }
  // P4/E1 (heap waterfall 2/6): the heap with the classic-BT controller/host
  // allocated — now AFTER the classic-only diet above, so this is the post-diet
  // bt-stack figure the floor re-tune needs. It remains the single biggest drop
  // in the waterfall, so it is logged on the FIRST bring-up only (begin() is
  // idempotent).
  if (started_) heapWaterfall(HEAPW_STAGE_BT);
  // U-128 diagnostic: name the controller mode this boot actually produced and
  // whether the BLE memory really went away. "The heap is short" and "the diet
  // never took effect" are different faults with the same symptom, and only the
  // radio can say which one a given car has. One line, first bring-up only.

#if ESP_ARDUINO_VERSION_MAJOR >= 4
  if (started_) {
    Serial.printf("[BT] controller mode=%s ble-mem-released=%d\n",
                  btGetMode() == BT_MODE_CLASSIC_BT ? "Classic BT" : "BTDM",
                  btMemReleased(BT_MODE_BLE) ? 1 : 0);
  }

#endif
  return started_;

}

// U-79 / U-105: the deliberate transport switch. Called ONLY when the owner
// turns Bluetooth off (WIFICFG;BT;OFF) — the old "one transport connected
// powers the OTHER down" power-save teardown is gone (U-105; both transports
// stay up together when both are enabled). begin() brings it back; connected()
// reports false while stopped so the rest of the system sees an honest "no BT
// client".

void BluetoothComm::stop() {
  TRANSPORT_POWER_ENTER_CRITICAL();
  if (!started_) {
    TRANSPORT_POWER_EXIT_CRITICAL();
    return;
  }
  started_ = false;
  TRANSPORT_POWER_EXIT_CRITICAL();
  // SerialBT.end() can take time - do it outside critical section
  SerialBT.end();
  Serial.println("[BT] stopped");

}

// T-7b recovery for a WEDGED BT stack (used only by the prolonged-disconnect
// watchdog in the .ino). Throttled to once per 60 s.
//
// OWNER BUG 2026-10-02 ("the car resets when I switch the wifi router from the
// app") - ROOT CAUSE, and it was NOT the ROUTERS;USE path (that is cd3158f,
// separate). Switching the car to the home router takes the phone OFF the
// car's BT, so `hasClient()` goes false and STAYS false. After
// BT_HARD_RESTART_MS the watchdog called this, and the old escalation here
// did `ESP.restart()` when the re-init failed - so the car REBOOTED mid
// handoff, came back on its own AP, and the switch never completed. Worse:
// this ran on a 60 s throttle FOREVER, so an unattended car parked on the
// router rebooted on a loop.
//
// THE RULE (F-60): a transport failure must NEVER take down the whole car.
// The WiFi side (own AP + STA + the app's control path) is what keeps the car
// reachable and driveable; if BT cannot come back, that is a BT problem to
// report, not a reason to reset a working car. So:
//   - no ESP.restart() from here, ever;
//   - a failed re-init is reported and the car KEEPS RUNNING (the watchdog
//     re-arms from the .ino, so a later attempt still happens).

bool BluetoothComm::restart() {
  static unsigned long lastRestartMs = 0;
  unsigned long now = millis();
  if (now - lastRestartMs < 60000) {
    FW_LOG_VERBOSE("[BT] Restart throttled (last restart < 60s ago)\n");
    return false;
  }
  lastRestartMs = now;
  FW_LOG_VERBOSE("[BT] restart requested\n");
  // SerialBT.end() can take time - do it outside critical section
  TRANSPORT_POWER_ENTER_CRITICAL();
  bool wasStarted = started_;
  started_ = false;
  TRANSPORT_POWER_EXIT_CRITICAL();
  if (wasStarted) {
    SerialBT.end();
  }
  delay(80);
  if (!begin()) {
    // F-60: report, do NOT reset. The car stays on its AP / router and stays
    // controllable; the watchdog re-arms and we try again later.
    Serial.println("[BT] WARN: BT re-init failed - continuing without BT "
                    "(car stays reachable; no reboot)");
    return false;
  }
  lastActivityMs = millis();
  // 2026-12-01: re-init clears the wedge verdict so the next client is measured
  // from scratch instead of inheriting the stalled session's timestamp.
  lastProgressMs_ = millis();
  txSinceAttach_ = false;
  attached_ = false;
  return true;

}

size_t BluetoothComm::available() {
  return SerialBT.available();

}

int BluetoothComm::read() {
  crashRtcMark("bt-read");
  int c = SerialBT.read();
  if (c >= 0) {
    lastActivityMs = millis();
    rxSinceAttach_ = true;
    // 2026-12-01: a byte FROM the phone is progress too. Before this, only a
    // successful write counted, so a link the app was actively driving could
    // still be declared stalled by a write-side hiccup.
    lastProgressMs_ = millis();
  }
  return c;

}

size_t BluetoothComm::readBytes(char* buf, size_t len, unsigned long timeoutMs) {
  if (!buf || len == 0) return 0;
    crashRtcMark("bt-read");
  size_t n = SerialBT.readBytes(buf, len);
  if (n > 0) {
    lastActivityMs = millis();
    rxSinceAttach_ = true;
    lastProgressMs_ = millis();  // 2026-12-01: RX is liveness as well as TX
    buf[(n < len) ? n : len - 1] = '\0';
  }
  return n;

}

int BluetoothComm::peek() {
  return SerialBT.peek();

}

size_t BluetoothComm::write(const char* buf, size_t len) {
  // No SPP client: do not enqueue. The core's TX task blocks on SPP_CONNECTED
  // with the first queued packet, so every write while nobody is attached
  // fills the 32-slot TX ring (up to ~22 kB of malloc'd STATE frames) and
  // starves the heap until another task's lazy mutex allocation aborts.
  if (!SerialBT.hasClient()) return 0;
  crashRtcMark("bt-write");
  size_t n = SerialBT.write((const uint8_t*)buf, len);
  if (n > 0) {
    lastActivityMs = millis();
    // 2026-12-01: one half of the liveness proof. BluetoothSerial::write()
    // returns 0 when the SPP channel is really closed even while hasClient()
    // still says attached. The other half is a byte FROM the phone (read()).
    lastProgressMs_ = millis();
    txSinceAttach_ = true;
  }
  return n;

}

bool BluetoothComm::send(const char* msg) {
  if (!msg) return false;
  return write(msg, strlen(msg)) > 0;

}

void BluetoothComm::flush() {
  SerialBT.flush();

}

bool BluetoothComm::connected() {
  // L2: latch connected() false for 3s after a drop so the app sees the
  // disconnect immediately even while hasClient() still reads true.
  if (clientDroppedMs_ != 0 && millis() - clientDroppedMs_ < 3000) {
    return false;
  }
  // Liveness is the CURRENT attachment, never a memory of one.
  //
  // U-142 (owner bench 2026-11-27: "bluetooth pairs but doesn't connect, the
  // wi-fi shows the network but doesn't connect"): this briefly latched a
  // `clientConnectedSinceBoot_` flag, so once a single SPP client had EVER
  // attached, connected() answered true for the rest of the uptime. Every
  // consumer treats this as live liveness, so the latch did real damage:
  //   - arbitrateLinkOwnership() saw `btLive` forever, called suspendAP() and
  //     left the own hotspot PARKED, so the phone saw the beacon but could not
  //     finish a join;
  //   - setOtherLinkParked(true) kept LINKCAP at 0, so the app refused every
  //     reconnect until a power cycle (the S-04/S-08 reports returning);
  //   - maybeCheckSupplyAndBTWatchdog() could never see a real drop, so the
  //     BT hard-restart recovery was dead code.
  // ESP32 shares one 2.4 GHz radio between Wi-Fi and BT, so a parked AP plus a
  // never-reconnecting SPP link is exactly "both signals visible, neither
  // connects". Report the socket, not the history.
  //
  // U-142 (4WD4M parity, 2.0.4): the CURRENT attachment is still not enough on
  // its own — hasClient() can stay latched after the phone is gone, which is the
  // wedge the U-141 latch was trying (and failing) to paper over. The liveness
  // proof is TX PROGRESS: ModeManager broadcasts STATE every STATE_INTERVAL_MS
  // (1.5 s) and BluetoothSerial::write() returns 0 when the SPP channel is
  // really closed even while hasClient() still says attached. A socket that has
  // accepted nothing for BT_SPP_STALL_MS is reported DOWN, which releases
  // the AP park after LINK_OWNER_HOLD_MS and hands the false edge to the
  // BT_HARD_RESTART_MS watchdog — recovery without a power cycle.
  // 2026-12-01 (owner bench: "the car shows connected, the app never sees it"):
  // the TX-progress rule above was itself incomplete — it only armed after a
  // successful write, so a socket that never accepted a byte reported connected
  // for the whole uptime. The window now opens at attachment and is fed by a
  // byte in EITHER direction (read()/readBytes()/write()). A client that moves
  // nothing for BT_SPP_STALL_MS is DOWN, which releases the AP park and lets the
  // app reconnect.
  if (!started_ || !SerialBT.hasClient()) {
    if (attached_) {
      Serial.printf("[BT] SPP client detached (heap=%u)\n",
                    static_cast<unsigned>(ESP.getFreeHeap()));
    }
    // The next attachment starts a fresh measurement.
    attached_ = false;
    txSinceAttach_ = false;
    rxSinceAttach_ = false;
    return false;
  }
  if (!attached_) {
    // First sighting of THIS client: open the progress window here. A brand-new
    // client must not be judged against a timestamp from a previous session.
    // Stall detection (sppWedged, 5 s) handles dead connections; no drop latch
    // needed — it caused a deadlock where the car waited for data that never
    // came because the car itself never sent STATE.
    attached_ = true;
    lastProgressMs_ = millis();
    Serial.printf("[BT] SPP client attached (heap=%u)\n",
                  static_cast<unsigned>(ESP.getFreeHeap()));
  }
  // A real app session sends REQ_STATE immediately after the RFCOMM socket
  // opens. Until that first byte arrives this is a half-open / stale phone
  // attempt: do not report connected (so Wi-Fi is NOT parked and no STATE is
  // written into a socket nobody reads), and drop it after the short stall
  // window so the phone's native connect clears its ALREADY_CONNECTING state.
  if (!rxSinceAttach_) {
    if (millis() - lastProgressMs_ > BT_SPP_STALL_MS) {
      Serial.printf("[BT] SPP stale - no app data for %lu ms, disconnecting "
                    "(heap=%u)\n",
                    static_cast<unsigned long>(millis() - lastProgressMs_),
                    static_cast<unsigned>(ESP.getFreeHeap()));
      (void)SerialBT.disconnect();
      attached_ = false;
      txSinceAttach_ = false;
      rxSinceAttach_ = false;
    }
    return false;
  }
  if (sppWedged()) {
    Serial.printf("[BT] SPP stalled - no RX/TX progress for %lu ms, "
                  "disconnecting (heap=%u)\n",
                  static_cast<unsigned long>(millis() - lastProgressMs_),
                  static_cast<unsigned>(ESP.getFreeHeap()));
    (void)SerialBT.disconnect();
    attached_ = false;
    txSinceAttach_ = false;
    rxSinceAttach_ = false;
    return false;
  }
  return true;

}

void BluetoothComm::markClientDropped() {
  TRANSPORT_POWER_ENTER_CRITICAL();
  attached_ = false;
  clientDroppedMs_ = millis();
  txSinceAttach_ = false;
  rxSinceAttach_ = false;
  lastProgressMs_ = millis();
  // Stall detection (sppWedged, 5 s) handles dead connections. No drop latch.
  TRANSPORT_POWER_EXIT_CRITICAL();
  Serial.println("[LINK] Bluetooth app disconnect acknowledged");

}

// 2026-12-01: has this attachment stopped moving bytes in EITHER direction?
//
// The window opens when the client appears, not when the first write succeeds.
// That distinction is the defect this replaces: `txSinceAttach_` used to gate
// the whole measurement, so an SPP socket that attached and then accepted
// nothing was never measured at all and reported connected forever — the AP
// stayed parked (phone sees the beacon, cannot join) and LINKCAP stayed 0 (the
// app refuses to reconnect). `millis()` subtraction is unsigned, so the
// rollover at ~49 days is handled by the wrap.

bool BluetoothComm::sppWedged() const {
  return attached_ &&
         (static_cast<unsigned long>(millis() - lastProgressMs_) > BT_SPP_STALL_MS);

}

// All command parsing lives in ModeManager::handleCommand() (T-1 single
// command path) — BluetoothComm is a pure transport.
