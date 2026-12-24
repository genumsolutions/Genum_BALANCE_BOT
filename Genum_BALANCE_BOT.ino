// =====================================================================
// Genum_BALANCE_BOT — multimode 2WD1M car firmware (ESP32 + L298N + servo)
// File: Genum_BALANCE_BOT.ino — entry point: boot, boot splash, watchdog,
//       drive-mode wiring + transport enforcement (always-on web + SPP)
// Property of GENUM SOLUTIONS PVT. LTD.
// =====================================================================
#include <Arduino.h>
#include "Config.h"
#include "CrashLog.h"      // U-95/F-79: persisted "why did the car restart"
#include "MotorControl.h"
#include "CommInterface.h"
#include "BluetoothComm.h"
#include "OledDisplay.h"
#include "ModeManager.h"
#include "AutoControl.h"
#include "ParamsStore.h"
#include "WebServerComm.h"
#include <Wire.h>
#include "esp_task_wdt.h"
#include <esp_system.h>  // U-70: esp_reset_reason(). U-96's brownout register write was removed — the threshold is Kconfig-baked and not settable from a sketch (see setup()).
#include <Preferences.h>  // U-79: last-used transport persistence

// U-79: Transport power arbitration mutex definition (matches extern in Config.h)
portMUX_TYPE transportPowerMux = portMUX_INITIALIZER_UNLOCKED;

L298NControl motor;
BluetoothComm btComm;
Oled_1_3 oled;
WebServerComm webServerComm;
ModeManager modeManager(&motor, &btComm, &oled);

static ModeManager::Mode lastMode = ModeManager::Mode::M2WD1M;

// T-7b (2WD1M-car parity): first disconnect sets the "healthy since" marker;
// once the link has been down for BT_HARD_RESTART_MS the BT stack is
// re-initialized (restart(), throttled to once per 60 s).
static unsigned long btLastConnectedOkMs = 0;

// F-60 (owner bug 2026-10-02, "the car resets when I switch the wifi router
// from the app"): the watchdog below used to treat "no BT client" as "the BT
// stack is wedged". Those are NOT the same thing. A car parked on its own AP
// or on the home router with nobody connected over BT is perfectly HEALTHY -
// and switching the car to the home router is EXACTLY that state (the phone
// leaves BT to follow the car onto the router). So after BT_HARD_RESTART_MS
// the watchdog tore the stack down, and the old escalation rebooted the car.
// The discriminator is not time, it is TRANSITION: only a link that was
// CONNECTED and then dropped can be a fault. A stack that has never had a
// client since boot is simply unused. Armed on the first real connection and
// re-armed by a fresh connection, so a genuine mid-session drop still recovers.
static bool btEverConnected = false;

// ===== U-79 / U-105 (2026-10-13): TRANSPORT AVAILABILITY (owner ruling) =====
// Every pass the loop enforces two persisted switches instead of the old
// one-client-powers-the-other-down arbitration:
//   - Wi-Fi ON (`botcfg/t_wifi`)  -> web layer up (own hotspot + router link)
//   - Bluetooth ON (`botcfg/t_bt`) -> BT advertising up
// Both default ON, so a first-flash car is open on BOTH transports at once and
// both can be connected SIMULTANEOUSLY (the old "one client switches the other
// off" teardown is gone — the owner asked to connect to both at the same time).
// The car never runs with both off: the command path refuses it and this loop
// clamps again. Boot auto-join of the last-switched router (U-98) is gated by
// `botcfg/boot_autojoin` inside armBootAutoJoin() and no-ops when nothing is
// stored; the own hotspot beacon stays up the whole time (never parked, U-105).
static bool webUp = false;   // web layer (AP + HTTP/WS + router join) is up
static bool btUp = false;    // Bluetooth SPP is up

// P6 (2026-10-17, owner item D): record each link UP/DOWN transition in the
// bounded event ring, edge-gated (one entry per transition, never per loop
// pass). The first call establishes the baseline without inventing events.
static void trackLinkEvents(bool btNow, bool webNow) {
  static bool seen = false, btPrev = false, webPrev = false;
  if (!seen) {
    btPrev = btNow;
    webPrev = webNow;
    seen = true;
    return;
  }
  if (btNow && !btPrev) crashLogEvent(CAR_EV_LINKUP, 0, "bt");
  if (!btNow && btPrev) crashLogEvent(CAR_EV_LINKDOWN, 0, "bt");
  if (webNow && !webPrev) crashLogEvent(CAR_EV_LINKUP, 0, "wifi");
  if (!webNow && webPrev) crashLogEvent(CAR_EV_LINKDOWN, 0, "wifi");
  btPrev = btNow;
  webPrev = webNow;
}
// Legacy: `last_transport` / the idle-grace counters were removed with the
// teardown arbitration they belonged to (U-105). The NVS key is no longer wiped
// on a fresh install (invariant 19, 2026-12-01); FACTORY;RESET still clears it.

// U-110: bring Bluetooth advertising up and report the TRUTH.
// Declared here and DEFINED after setup() on purpose: the crash-record gate
// looks for the first `(motor|btComm|oled).begin(` in the file
// and requires it to follow crashLogBegin(); defining the helper's body (which
// calls btComm.begin()) above setup() would sort that call before the record.
static bool ensureBtAdvertising();

// FACTORY;RESET: after the ack rides one STATE frame, restart so the car comes
// back with every stored value at its default. 0 = no restart pending.
static unsigned long factoryRestartAtMs = 0;
// App "Restart car" button (RESTART / REBOOT): stop the drive, ack, then
// restart WITHOUT wiping any stored setting. 0 = no restart pending.
static unsigned long softRestartAtMs = 0;

// U-129 link-ownership park flags (declared before setup() so the LINK;DROP
// hook can clear them, 4WD4M 3.0.23 parity).
static bool btParked = false;    // Bluetooth stopped because Wi-Fi owns the link
static bool wifiParked = false;  // own AP parked because Bluetooth owns the link
static unsigned long linkIdleSinceMs = 0;
// Deferred router rejoin after a Wi-Fi drop, so Bluetooth can come up first.
static bool rejoinDeferred = false;
static unsigned long rejoinDeferredUntil = 0;

void setup() {
  Serial.begin(115200);
  delay(50);
#if BOT_DHCP_TRACE
  // 2026-12-21: show the DHCP server's own log while a client joins the own AP.
  esp_log_level_set("dhcps", ESP_LOG_DEBUG);
  esp_log_level_set("wifi", ESP_LOG_INFO);
  esp_log_level_set("BT_APPL", ESP_LOG_INFO);
  esp_log_level_set("BT_BTM", ESP_LOG_INFO);
#endif

  // Invariant 19 (owner ruling): a firmware version change NEVER erases the
  // saved routers, the stored pair or the settings. The old one-shot clean
  // slate block was tied to a version mark (0x1013), so every mark/version
  // bump wiped botcfg on first boot - the router memory lost on restart.
  // FACTORY;RESET is the only wipe; markFirmwareVersion() only records the
  // version. Nothing to erase here.

  // U-95 / F-79: say WHY the car is booting, and REMEMBER it.
  // This block used to be a switch that printed a reset reason to the serial
  // line and nothing else. Two separate failures were sitting in it:
  //  1. The serial line is unreadable in the field. The owner reported "the car
  //     resets again and again" and no cause could be attached, because the
  //     cause was printed at the exact moment of the reset on a wire nobody was
  //     attached to. A diagnostic that can only be read with a bench tool at
  //     the instant of failure is not a diagnostic the owner has.
  //  2. The label the owner was told to look for was UNREACHABLE. The banner
  //     said "if it says TASK WATCHDOG, loop() blocked" - but the watchdog was
  //     configured with .trigger_panic = true below, which routes a task
  //     watchdog trip through the panic handler and reports ESP_RST_PANIC.
  //     So ESP_RST_TASK_WDT could never be printed, and the one line that would
  //     have identified a hung loop() always read "crash" instead. That is how a
  //     watchdog starvation turned into a week of "why does it reset".
  // crashLogBegin() fixes both: the reason is mapped in ONE place (two
  // independent mappers of the same enum is exactly the shape that lets one of
  // them go stale - F-82), the record is persisted, and it counts boots, so a
  // reboot loop is a number instead of a feeling. Call it FIRST: the heap it
  // records is the boot heap only if nothing has allocated yet.
  crashLogBegin();

  // Pre-initialise the VFS/UART stdout lock while the heap is still large.
  // uart_write creates that recursive mutex lazily; if the FIRST stdio write
  // comes from another task (mDNS/lwIP on the tcpip thread) with a starved
  // heap, xQueueCreateMutex() returns NULL and lock_init_generic() aborts.
  printf("\n");
  fflush(stdout);

  // P4/E1 (heap waterfall 1/6): the boot heap, taken BEFORE the [BOOT] block
  // below prints and allocates. crashLogBegin() has already recorded heapAtBoot,
  // so this is the same number the crash record carries.
  heapWaterfall(HEAPW_STAGE_BOOT);
  {
    const CrashInfo& ci = crashLogInfo();
    Serial.printf("[BOOT] reset reason: %s\n", ci.label);
    if (ci.crashCount > 0) {
      // The line that matters: it means the car restarted on its own. Say HOW
      // MANY times, because "it resets again and again" and "it reset 41 times
      // in 10 minutes" lead to completely different investigations.
      Serial.printf("[BOOT] *** UNSOLICITED RESTART #%u - last was %s, phase '%s', heap %u ***\n",
                    (unsigned)ci.crashCount, ci.label, ci.phase, (unsigned)ci.heapAtBoot);
      Serial.println("[BOOT] *** TASK_WDT means loop() blocked; PANIC means a crash ***");
      Serial.println("[BOOT] *** also on the OLED header and in /status JSON ***");
    }
  }

  // U-106: the boot breadcrumb is armed by crashLogBegin() ("boot"); name the
  // bring-up.  Every subsystem adds its own mark as it runs.
  crashRtcMark("setup");

  // F-24: esp32 core 3.x task watchdog - reconfigure FIRST (the core
  // pre-initializes the TWDT), loopTask ONLY (idle_core_mask = 0; subscribing
  // idle tasks caused a ~19s reboot loop). A genuine loop hang still aborts
  // after LOOP_TASK_WDT_TIMEOUT_MS (10 s since U-95 Phase 1b, 5 s before — the
  // WebSockets library's untunable 5 s read / 5-8 s write fit strictly under
  // it now, each fed immediately before it runs); normal loop work can never
  // starve an idle task.
  // U-95/F-79 used .trigger_panic = false to get ESP_RST_TASK_WDT. FIELD
  // EVIDENCE 2026-12-22 (owner device test): with panic off the blocked loop
  // only PRINTS "task_wdt: Task watchdog got triggered" every 10 s and the car
  // stays frozen until a power cycle (log 15:43:15..15:44:05, no reset). So it
  // never recovers and never records. Panic ON resets the car in 10 s; the
  // crash record is reason PANIC with the RTC phase naming the blocked step.
  // U-95/F-77: timeout_ms is not just a number here, it is the OTHER HALF of
  // the invariant that HTTP_BODY_BUDGET_MS has to respect, so the two are tied
  // together at compile time rather than left to agree by inspection. They
  // previously read 5000 and 6000 in two files with a comment asserting the
  // relationship was fine — which is how the guard ended up longer than the
  // thing it was guarding (static_assert in WebServerComm.cpp enforces it now).
  esp_task_wdt_config_t wdt_cfg = {
    .timeout_ms = LOOP_TASK_WDT_TIMEOUT_MS,
    .idle_core_mask = 0,
    // Owner 2026-12-22 (freeze after AP -> router switch): .trigger_panic was
    // false, so a blocked loopTask only PRINTED "task_wdt" every 10 s and the
    // car stayed frozen until a power cycle. With panic on, the trip resets
    // the chip in LOOP_TASK_WDT_TIMEOUT_MS: the car comes back by itself and
    // the crash record (reason + RTC phase) names where loop() blocked.
    .trigger_panic = true,
  };
  if (esp_task_wdt_reconfigure(&wdt_cfg) != ESP_OK) {
    esp_task_wdt_init(&wdt_cfg);
  }
  esp_task_wdt_add(NULL);

  // U-96 (CORRECTED): brownout threshold — there is nothing to set here, and
  // the earlier attempt to set it was doubly wrong.
  // The two mistakes this replaces, both of which cost a broken build:
  //  1. THE REGISTER IS NOT REACHABLE. It used to be written directly as
  //     RTC_CNTL_BROWN_OUT_DET_LVL_SEL_REG. On core 3.3.x there is no such
  //     symbol anywhere — grepping all of esp32-libs finds no DET_LVL register
  //     at all. Brownout moved to a Kconfig option compiled into the
  //     prebuilt esp32-libs; the only public entry point, esp_brownout_init(),
  //     takes no level argument. A sketch CANNOT change this threshold on this
  //     core. The first fix swapped the old name for CONFIG_BROWNOUT_
  //     DET_LVL_SEL_REG, which is simply the Kconfig symbol misread as a
  //     register — it is not one, and it does not exist either.
  //  2. THE INTENT WAS BACKWARDS. The old comment claimed "0 = 2.69V,
  //     1 = 2.42V (default 1)" and wrote 0 to "raise" it. IDF's actual table
  //     runs the other way: SEL_0 is the LOWEST of the eight levels (~2.43V)
  //     and SEL_7 the highest (~2.80V). Writing 0 would have LOWERED the
  //     threshold. So the change was not merely impossible, it was aimed the
  //     wrong way round.
  // The good news is that the mitigation is already in effect: the prebuilt
  // core ships CONFIG_ESP_BROWNOUT_DET_LVL_SEL_0 — i.e. level 0, the LOWEST
  // and therefore most tolerant setting available. The brief WiFi AP+STA init
  // spike does not fake a brownout on this build. The compile-time guard below
  // pins that fact so a future core bump that changes the default fails the
  // BUILD rather than silently reintroducing spurious resets.
  // This is still mitigation, not a cure. If the supply cannot sustain 3.3V
  // under load the car WILL brownout — that is hardware, and the owner has to
  // fix the power source. See FAILSAFE.md.
#if defined(CONFIG_ESP_BROWNOUT_DET_LVL) && (CONFIG_ESP_BROWNOUT_DET_LVL != 0)
#error "Brownout level is no longer 0 (most tolerant). U-96 assumed the prebuilt core ships level 0; it does not. Re-check the brownout mitigation in setup() against this core's IDF brownout table before removing this guard."
#endif

  // U-96: power-budgeted boot. Stagger power-intensive init so marginal supplies
  // don't brownout-reset the car. Motors (H-bridge) deferred to end of setup.
  // U-110: Bluetooth is NOT started here — it goes up after the Wi-Fi radio has
  // settled into its resting AP_STA mode (see the BT bring-up below); the
  // OLED stays first because it is the lightest load and the earliest visible
  // sign of life.
  oled.begin();

  pinMode(SWITCH_PIN, INPUT_PULLUP);
  pinMode(SWITCH_PIN_ALT, INPUT_PULLUP);
  delay(80);  // let supply settle after OLED init

  webServerComm.init();
  webServerComm.setModeManager(&modeManager);
  // 2026-12-01 (invariant 19): record this firmware's version mark. A re-flash
  // KEEPS the saved routers and transport settings — the car returns to its last
  // used network; only FACTORY;RESET clears them. Runs before the loads below so
  // they read the same NVS this mark was written to.
  webServerComm.markFirmwareVersion();
  // T-33: load app-provisioned credentials NOW that NVS is live. The
  // WebServerComm GLOBAL constructor runs before the Arduino core's
  // nvs_flash_init(), so reading Preferences there always failed — the car
  // silently reverted to the compile-time default WiFi after every power
  // cycle. Must run BEFORE applyBootState() so a restored SERVER session
  // rejoins the user's router, not the default.
  webServerComm.loadStoredWifi();
  // T-13: restore the last mode + speed from NVS (validated + clamped in
  // applyBootState). v2: mode is a DRIVE concept only (2WD1M is the single
  // live mode here; 4WD4M survives as a CS alias); the web layer below is
  // started unconditionally BEFORE this
  // so the car is always reachable. The donor's restored-SERVER special case
  // is gone — no mode implies a transport anymore.
  // v1.4.0 provisioning: WIFICFG lines (app → BT) are intercepted before any
  // other command path, in every mode. Replies ride STATE as REPLY=….
  // T-48 (round-5): ROUTERS;… registry commands ride the SAME hook (single
  // system-command entry point — FAILSAFE W-14/F-21).
  // v2: WIFICFG NO LONGER SWITCHES MODE — the car stays in 2WD1M; the web
  // layer rejoins the new network while every transport stays live.
  modeManager.setSystemCommandHook([](const char* cmd) -> bool {
    if (strcmp(cmd, "LINK;DROP") == 0 || strcmp(cmd, "LINK;DROP;BT") == 0 ||
        strcmp(cmd, "LINK;DROP;WIFI") == 0) {
      crashRtcMark("link-drop");
      // Symmetrical teardown on BOTH transports: a LINK;DROP;WIFI must also clear
      // the Bluetooth attached-verdict (so a second connect to BT after dropping
      // Wi-Fi does not collide with stale BT state), and a LINK;DROP;BT must
      // clear the Wi-Fi side. Without this the car can stay stuck in BT methods
      // while the app shows "not connected" and no Wi-Fi details.
      webServerComm.markClientDropped();
      btComm.markClientDropped();

      // A Bluetooth disconnect request: release the BT stack BEFORE bringing
      // the Wi-Fi radio back. Bringing Wi-Fi up while BT still holds its ~100 kB
      // stack dropped free heap to ~13 kB and froze/restarted the car.
      const bool droppingBt = strcmp(cmd, "LINK;DROP;BT") == 0;
      const bool droppingWifi = !droppingBt;
      if (droppingBt && btUp && btComm.connected()) {
        btComm.stop();
        btUp = false;
      }

      // 2026-12-17 (4WD4M 3.0.23 parity): the app asked for the drop, so the
      // ownership park ends NOW - no stale parked flag may keep the other
      // transport down after a handover.
      btParked = false;
      wifiParked = false;
      webServerComm.setOtherLinkParked(false);
      linkIdleSinceMs = 0;
      // Own hotspot is the active network: nothing is owed to a router, so
      // clear any owed/queued join (keeps Bluetooth from being parked by a
      // join that is not running).
      // 2026-12-22 (owner): only a car that is actually ON the router (routerWanted)
      // owes a rejoin. A saved router that the car is not using must never make a
      // link drop or a Bluetooth session switch the car to that router.
      if (!webServerComm.routerWanted()) webServerComm.resetJoinState();
      // Bring the hotspot + page back when no Bluetooth client still owns the
      // link; otherwise the arbitrate pass restores it after the BT drop.
      if (!btUp || !btComm.connected()) {
        // Deferred rejoin: on a Wi-Fi drop, do NOT start the router rejoin in
        // this pass. Starting it now parks Bluetooth for the whole join (the
        // "Bluetooth connect timed out" report). Instead bring the hotspot up
        // without a rejoin, let Bluetooth advertise, and start the rejoin later
        // from loop() once Bluetooth has had its chance (or it never connects).
        if (droppingWifi && webServerComm.routerWanted()) {
          webServerComm.setRejoinSuppressed(true);
        }
        webServerComm.radioOnAfterBt();
        webServerComm.setRejoinSuppressed(false);
        webServerComm.radioDown_ = false;
        webServerComm.resumeAP();
        if (droppingWifi && webServerComm.routerWanted()) {
          rejoinDeferred = true;
          rejoinDeferredUntil = millis() + 8000;
          Serial.println("[LINK] router rejoin deferred 8s for Bluetooth");
        }
      }
      // Re-advertise Bluetooth promptly only after a Wi-Fi drop: the phone is
      // switching Wi-Fi -> Bluetooth and dials Bluetooth right after the drop;
      // waiting left it off-air and the next dial hit ALREADY_CONNECTING
      // ("already attempting"). A BT drop is the Bluetooth -> Wi-Fi handoff:
      // re-advertising BT here made it compete with the Wi-Fi join the phone is
      // about to start (unstable Bluetooth on a router), so hold it and let the
      // loop's arbitration bring it back when the link is free.
      if (droppingWifi) {
        delay(200);
        btUp = btComm.begin();
        Serial.printf("[LINK] Bluetooth re-advertised after drop=%d\n", btUp ? 1 : 0);
      } else if (droppingBt) {
        Serial.println("[LINK] Bluetooth held after BT drop for Wi-Fi handoff");
      }
      modeManager.onLinkLost();
      modeManager.queueReply("LINK;DROPPED");
      modeManager.sendState();
      return true;
    }
    // App "Restart car" button: ack over STATE, stop the drive, reboot clean
    // (no settings wiped). Works over every transport in every mode.
    if (strcasecmp(cmd, "RESTART") == 0 || strcasecmp(cmd, "REBOOT") == 0) {
      Serial.println("[CMD] RESTART");
      modeManager.onLinkLost();
      modeManager.queueReply("RESTART;OK");
      modeManager.sendState();
      softRestartAtMs = millis();
      if (softRestartAtMs == 0) softRestartAtMs = 1;
      return true;
    }
    // Ramp speed toggle: RAMP;ON / RAMP;OFF (or RAMP 1/0).
    if (strncasecmp(cmd, "RAMP", 4) == 0) {
      bool on = true;
      const char* p = cmd + 4;
      while (*p == ';' || *p == ' ' || *p == ':') p++;
      if (*p) {
        if (strcasecmp(p, "OFF") == 0 || strcmp(p, "0") == 0) on = false;
        else if (strcasecmp(p, "ON") == 0 || strcmp(p, "1") == 0) on = true;
      }
      modeManager.setRampEnabled(on);
      Serial.printf("[CMD] RAMP %s\n", on ? "ON" : "OFF");
      modeManager.queueReply(on ? "RAMP;OK;1" : "RAMP;OK;0");
      modeManager.sendState();
      return true;
    }
    // Max speed cap (beginner cap): MAXSPD<n> (100..255).
    if (strncasecmp(cmd, "MAXSPD", 6) == 0) {
      int val = atoi(cmd + 6);
      modeManager.setMaxSpeedCap(val);
      Serial.printf("[CMD] MAXSPD %d\n", modeManager.getMaxSpeedCap());
      modeManager.queueReply("MAXSPD;OK");
      modeManager.sendState();
      return true;
    }
    // Receipt trace (4WD4M 3.0.19, ported): a serial log alone must prove
    // whether FACTORY;RESET / ROUTERS;USE ever reached the car.
    if (strncasecmp(cmd, "LINK", 4) == 0 || strncasecmp(cmd, "ROUTERS", 7) == 0 ||
        strncasecmp(cmd, "WIFICFG", 7) == 0 ||
        strncasecmp(cmd, "FACTORY", 7) == 0 || strncasecmp(cmd, "TIME", 4) == 0 ||
        strncasecmp(cmd, "LOG", 3) == 0) {
      Serial.printf("[CMD] %s\n", cmd);
    }
    const bool isRouterCmd = webServerComm.handleRouterCommand(cmd);
    const bool isWifiCmd = webServerComm.handleWifiConfigCommand(cmd);
    // U-108 Phase 7: FACTORY;RESET (fresh start) + TIME;<epoch> (the app's clock)
    // ride the SAME single system-command entry point — they are not drive
    // commands and must work in every mode over every transport.
    const bool isFactoryCmd = webServerComm.handleFactoryCommand(cmd);
    // P6 (owner item D): the car's EVENT LOG — LOG? / LOG;GET;<n> / LOG;CLEAR
    // ride the SAME single system-command entry point; replies ride STATE as
    // REPLY=… (bounded ≤191 bytes, three events per GET window).
    const bool isLogCmd = webServerComm.handleLogCommand(cmd);
    if (!isRouterCmd && !isWifiCmd && !isFactoryCmd && !isLogCmd) return false;
    // T10/T3 (2026-11-26 device round): a successful FACTORY;RESET has wiped
    // NVS. The running session's RAM copies (mode, speed, trim, steer limit)
    // and the OLED must land on the same defaults in THIS tick, or the panel
    // keeps the pre-reset state and the app's next sync reads it straight back.
    // Keyed on the reply, so a FACTORY? query or a syntax error can never
    // trigger a wipe's side effects.
    if (isFactoryCmd && webServerComm.lastWifiReply() == "FACTORY;CLEARED") {
      modeManager.factoryResetState();
      // Give the app time to receive the FACTORY;CLEARED reply, then reboot.
      factoryRestartAtMs = millis();
      if (factoryRestartAtMs == 0) factoryRestartAtMs = 1;
    }
    if (webServerComm.lastWifiReply().length() > 0) {
      modeManager.queueReply(webServerComm.lastWifiReply().c_str());
      // T-35/T-63: fan the reply out over EVERY connected transport (STATE
      // carries REPLY=…). v2: no ESP_SER special case — both transports are
      // permanent, so the confirmation always reaches the app.
      modeManager.sendState();
      webServerComm.clearLastWifiReply();
    }
    return true;
  });
  webServerComm.loadSavedRouters();
  modeManager.applyBootState();

  // v2 ARCHITECTURE (owner plan 2026-09-28, Phase 1): web and Bluetooth are
  // permanent transport seams, but their persisted availability switches must
  // be honoured from the first boot pass, not only after loop() runs. In
  // Bluetooth-only mode, starting Wi-Fi here would briefly raise the radio and
  // arm its remembered-router work despite the owner's OFF setting. When both
  // are enabled, Wi-Fi remains first and Bluetooth is admitted only if the
  // second-link heap budget permits it; the loop retries after the heap recovers.
  const bool wifiEnabledAtBoot = webServerComm.wifiEnabled();
  const bool btEnabledAtBoot = webServerComm.btEnabled();
  Serial.printf("[BOOT] radios wifi=%d bt=%d heap=%u\n",
                wifiEnabledAtBoot ? 1 : 0, btEnabledAtBoot ? 1 : 0,
                static_cast<unsigned>(ESP.getFreeHeap()));
  if (wifiEnabledAtBoot) {
    webServerComm.beginAlwaysOn();
    webUp = true;
    delay(80);  // let supply settle after WiFi AP+STA power spike
    if (!webServerComm.apIsUp()) {
      webUp = webServerComm.forceApUp();
    }
    Serial.printf("[BOOT] Wi-Fi bring-up ap=%d name=%s ip=%s\n",
                  webServerComm.apIsUp() ? 1 : 0,
                  webServerComm.apBroadcastId(),
                  WIFI_AP_IP);
  }

  modeManager.setAuxComm(&btComm);   // Bluetooth stays the aux transport
  modeManager.setComm(&webServerComm);  // comm_ = always-on web transport
  // U-98/Q1: a power-up returns to the last-switched router only when the
  // remembered-router setting is ON (`botcfg/boot_autojoin`, default OFF).
  // The app switch opts in through WIFICFG;AUTOJOIN;ON. armBootAutoJoin()
  // no-ops when nothing is stored or the setting is off, probes the air first
  // when armed, and keeps the own hotspot available if the router is absent.
  //
  // Armed BEFORE Bluetooth: the first join attempt needs the ~100 kB the
  // classic BT stack would otherwise take. Starting BT mid-join drops the
  // heap below the 32 kB STA floor and the association aborts on core 0.
  // 2026-12-21: armBootAutoJoin() itself now skips the hop while Bluetooth is
  // enabled - AP + STA + BT together starved the heap (22 kB), the hotspot
  // associated without DHCP, and SPP pairing stalled.
  if (wifiEnabledAtBoot) webServerComm.armBootAutoJoin();

  // U-110 (owner 2026-10-14): bring Bluetooth up AFTER Wi-Fi has settled into
  // AP_STA mode when Wi-Fi is enabled. If Wi-Fi is off, Bluetooth is the first
  // and only link. Hold it until the boot join's FIRST attempt resolves.
  if (btEnabledAtBoot) {
    if (!webServerComm.bootJoinBusy()) {
      // 3.0.3: boot reachability wins over the old second-link admission gate.
      // The loop remains responsible for heap-safe recovery after bring-up.
      btUp = ensureBtAdvertising();
      if (!btUp) btUp = btComm.begin();
      Serial.printf("[BOOT] Bluetooth bring-up=%d name=%s\n",
                    btUp ? 1 : 0, BT_SPP_NAME);
    } else {
      Serial.println("[BOOT] Bluetooth held until the boot router join resolves");
    }
  }
  webServerComm.refreshExtraInfo();

  // MPU6050 init for AUTO mode (old self-balance hardware pins: SDA 21, SCL 22).
  Wire.begin(MPU6050_SDA_PIN, MPU6050_SCL_PIN);
  if (modeManager.getAutoControl()) {
    bool mpuOk = modeManager.getAutoControl()->beginSensors(Wire);
    Serial.print("MPU6050 init: ");
    Serial.println(mpuOk ? "OK" : "FAILED");
    // Load persisted AUTO params on boot so AUTO mode starts without waiting
    // for a CFG command from the app/remote. Connections must be global and
    // stable in all modes at all times.
    PersistedParams persisted;
    if (paramsLoad(persisted)) {
      modeManager.getAutoControl()->applyReceivedTelemetry(persisted, false);
      Serial.println("[BOOT] AUTO params loaded from NVS");
    } else {
      // 2026-12-22: the built-in gains ARE the defaults. Without this the
      // controller stayed "not initialised" and AUTO did nothing (motors stopped,
      // no telemetry) until a PID line arrived.
      modeManager.getAutoControl()->applyDefaults(false);
      Serial.println("[BOOT] No saved AUTO params; using defaults");
    }
  }
  // U-96 + 3.0.7 power budget: the servo and the H-bridge are both deferred
  // past radio bring-up. The servo attaches after the Wi-Fi/BT spike settles,
  // and the bridge waits for the servo's own inrush to settle. The car is
  // reachable before either load is energised.
  delay(200);  // let the Wi-Fi/BT radios settle before the servo loads the rail
  modeManager.beginSteeringServo();
  delay(250);  // let the servo centre pulse settle before the bridge loads
  motor.begin();

  lastMode = modeManager.getMode();
}

static bool checkSwitchPressed() {
  static unsigned long lastTrigger = 0;
  static int lastState[2] = { HIGH, HIGH };
  static unsigned long debounceStart[2] = { 0, 0 };
  static bool armed[2] = { false, false };
  // Ignore the first 1.5 s: GPIO0 (BOOT pin, SWITCH_PIN_ALT) is a boot strap
  // pin and can read LOW briefly at power-on, which used to fire a false
  // mode cycle and leave the bot in a stub mode instead of 2WD1M.
  if (millis() < 1500) return false;
  // Shorter cooldown + non-blocking debounce so the button feels lighter.
  if (millis() - lastTrigger < 100) return false;

  const int pins[2] = { SWITCH_PIN, SWITCH_PIN_ALT };
  for (int k = 0; k < 2; k++) {
    int cur = digitalRead(pins[k]);
    if (!armed[k]) {
      // First sample defines the rest state; no edge on power-on.
      lastState[k] = cur;
      armed[k] = true;
      continue;
    }
    if (cur == LOW && lastState[k] == HIGH) {
      // Falling edge: start debounce timer.
      debounceStart[k] = millis();
    }
    if (debounceStart[k] != 0 && cur == LOW &&
        millis() - debounceStart[k] >= 5) {
      // Debounce window elapsed and still LOW — accept the press.
      lastState[k] = LOW;
      lastTrigger = millis();
      debounceStart[k] = 0;
      Serial.print("[BTN] switch pin=");
      Serial.print(pins[k]);
      Serial.println(" HIGH->LOW");
      return true;
    }
    if (cur == HIGH) {
      debounceStart[k] = 0;
    }
    lastState[k] = cur;
  }
  return false;
}

// T-7b/T-7c (2WD1M-car parity): low-voltage emergency stop (only when a
// divider is wired — VOLTAGE_MONITOR_PIN/VOLTAGE_CRITICAL_V in Config.h)
// plus the BT hard-restart watchdog for prolonged disconnects.
static void maybeCheckSupplyAndBTWatchdog() {
#ifdef VOLTAGE_MONITOR_PIN
  int raw = analogRead(VOLTAGE_MONITOR_PIN);
  float measuredV = (raw / 4095.0f) * 3.3f * 2.0f;
  if (measuredV < VOLTAGE_CRITICAL_V) {
    Serial.printf("[POWER] Low V=%.2fV — stopping motors\n", measuredV);
    motor.drive(Action::STOP, 0);
    if (modeManager.getAutoControl()) modeManager.getAutoControl()->resetFall();
    delay(50);
  }
#endif

  // F-60: arm the watchdog only on a link that was CONNECTED and then dropped.
  // A car that has never had a BT client is idle, not wedged - so parking it
  // on the router (or its own AP) can never trigger a stack teardown.
  // U-79: the whole watchdog is gated on btUp — while BT is deliberately OFF
  // (web client active, power policy) a "prolonged disconnect" is the POLICY,
  // not a wedged stack, and must never trigger a restart that would undo it.
  if (btUp) {
    if (btComm.connected()) {
      // P4/E1 (heap waterfall 3/6): a real SPP client just attached. Logged on
      // the false->true edge only (btEverConnected), so the line appears once per
      // fresh pairing, not once per loop pass.
      if (!btEverConnected) heapWaterfall(HEAPW_STAGE_SPP);
      btEverConnected = true;
      btLastConnectedOkMs = 0;
    } else if (btEverConnected) {
      if (btLastConnectedOkMs == 0) btLastConnectedOkMs = millis();
      else if (millis() - btLastConnectedOkMs > BT_HARD_RESTART_MS) {
        Serial.println("[BT-WD] Hard restart of BT via btComm due to prolonged disconnect");
        btComm.restart();
        btLastConnectedOkMs = millis();
      }
    }
  }
}

// U-110: bring Bluetooth advertising up and report the TRUTH.
// begin() is idempotent, so this is nearly free once SPP is running; while it
// keeps REFUSING (the radio can be momentarily busy right after a Wi-Fi mode
// change or a stop/start cycle) it is retried on a 2 s cadence rather than once
// per loop pass — a per-pass retry would hammer the BT controller during a
// fault, and the old code never retried at all (it set btUp = true without
// looking at the result), which could leave the car with no Bluetooth for the
// whole uptime.
static bool ensureBtAdvertising() {
  if (btComm.isStarted()) return true;
  static constexpr unsigned long BT_BEGIN_RETRY_MS = 500;
  static unsigned long lastAttemptMs = 0;
  const unsigned long now = millis();
  if (now - lastAttemptMs < BT_BEGIN_RETRY_MS) return false;
  lastAttemptMs = now;
  return btComm.begin();
}

// U-129 (owner 2026-11-21): EXCLUSIVE LINK OWNERSHIP.
// The owner's rule, verbatim: *"at first boot show both network open for the
// connection and when one gets connected turn off the other method… and both
// open up once the car is disconnected"*. So the two transports are OFFERED
// together but SERVED one at a time, and the model treats them as two methods
// rather than one radio:
//   offer state   both up, nobody connected   (heap ~21.7 kB — the window the
//                 measured both-links floor describes, now only transient)
//   Wi-Fi owner   a station joined the own AP, or a WS client is driving the
//                 car — Bluetooth is stopped  (heap ~123 kB)
//   BT owner      an SPP client is attached — the own AP is parked
//                 (heap ~81 kB)
// Tie-break, deliberately and only one way: if BOTH are live in the same pass,
// Wi-Fi keeps the link. It is the cheaper survivor (123 kB vs 81 kB left), it is
// the link with a UI that can explain itself (the page), and it is the one whose
// teardown is free (BluetoothSerial::end() does not touch the Wi-Fi driver).
// Parking is NOT the owner's transport OFF: no setting is persisted, `webUp`
// stays true, and the park ends by itself `LINK_OWNER_HOLD_MS` after the last
// client goes away. The hold exists because a phone drops its link for a second
// all the time (screen off, Wi-Fi roaming) and each drop must not churn the
// other radio. While anything is live the hold never starts, so a busy session
// cannot flap.
// (btParked / wifiParked / linkIdleSinceMs are declared above setup().)

static void arbitrateLinkOwnership() {
  // Only meaningful while BOTH methods are enabled. One method on is the owner's
  // own choice and the transport-enforcement chain below already holds it up.
  if (!(webServerComm.wifiEnabled() && webServerComm.btEnabled())) {
    if (btParked || wifiParked) {
      btParked = false;
      wifiParked = false;
      webServerComm.setOtherLinkParked(false);
      linkIdleSinceMs = 0;
    }
    return;
  }

  // Liveness is a DRIVER/STACK FACT, never a belief: a live WS client or an
  // attached SPP client.
  //
  // S-04 (owner bench report 2026-11-23): a station that is merely ASSOCIATED to
  // the own AP is no longer counted as a live Wi-Fi link. Android keeps the
  // Wi-Fi association after the app is closed, so `apStationCount() > 0` stayed
  // true with nobody driving, which held the U-129 park open against Bluetooth
  // forever: BT was stopped, `setOtherLinkParked(true)` kept LINKCAP at 0, and
  // the app then refused every reconnect until the car was power-cycled -
  // exactly the "car busy, works after a power cycle" report, and the same
  // reason Bluetooth would not come back on this car (S-08). The car's own page
  // talks over the port-81 WebSocket, so `hasWsClients()` is the true "a page is
  // open" signal and the station count adds only false positives.
  // Join priority (4WD4M 3.0.19, ported): a router join in progress outranks
  // a BT client — BT's ~104 kB drops the heap under the 32 kB STA floor and
  // the join is abandoned. Mere hotspot association still does NOT count
  // (S-04 below): wifiLive stays WS-client-based.
  const bool wifiLive = webServerComm.hasWsClients() ||
                        webServerComm.staJoinInProgress();
  const bool btLive = btUp && btComm.connected();
  const unsigned long now = millis();

  if (wifiLive || btLive) linkIdleSinceMs = 0;

  if (wifiLive) {
    if (btUp) {
      btComm.stop();
      btUp = false;
    }
    if (!btParked || wifiParked) {
      btParked = true;
      if (wifiParked) {
        // The station path came back while BT owned the link (the owner joined a
        // router, or the app reached the car over one): Wi-Fi takes over.
        webServerComm.radioOnAfterBt();
      webServerComm.radioDown_ = false;
        wifiParked = false;
      }
      webServerComm.setOtherLinkParked(true);
      Serial.printf("[LINK] Wi-Fi owns the link - Bluetooth parked until disconnect "
                    "(free=%u)\n",
                    static_cast<unsigned>(ESP.getFreeHeap()));
    }
    return;
  }

  if (btLive) {
    if (!wifiParked) {
      // 2026-12-13 (Phase 1, owner connection round): the rule is literal --
      // while Bluetooth serves, the Wi-Fi radio is OFF, not parked. Parking
      // kept both radios running at ~27 kB and starved the web layer, which
      // is why the page and the app looked dead while Bluetooth worked.
      webServerComm.radioOffForBt();
      wifiParked = true;
      btParked = false;
      webServerComm.setOtherLinkParked(true);
    }
    return;
  }

  // Nothing is live. Both methods are already offered unless one is parked; a
  // parked one re-opens only after the hold, so a one-second drop does not churn
  // the sibling radio.
  if (!btParked && !wifiParked && !webServerComm.radioDown()) return;
  if (linkIdleSinceMs == 0) {
    linkIdleSinceMs = now;
    return;
  }
  // 2026-12-23: when Wi-Fi drops and Bluetooth was parked, bring Bluetooth back
  // immediately instead of waiting LINK_OWNER_HOLD_MS. The owner switches methods
  // right after a disconnect, and the hold kept Bluetooth stopped long enough
  // for the app to time out ("already attempting"). Wi-Fi radio still waits for
  // the hold so a brief drop does not churn the hotspot.
  if (btParked) {
    btParked = false;
    Serial.println("[LINK] Bluetooth un-parked immediately after Wi-Fi drop");
  }
  if (now - linkIdleSinceMs < LINK_OWNER_HOLD_MS) return;
  if (wifiParked || webServerComm.radioDown()) {
    webServerComm.radioOnAfterBt();
    wifiParked = false;
  }
  if (btParked) {
    // Cleared, not raised here: the transport-enforcement chain below owns every
    // BT raise (it applies the idempotent ensureBtAdvertising() retry), and two
    // owners of the same radio start is how a raise loop gets written.
    btParked = false;
  }
  webServerComm.setOtherLinkParked(false);
  linkIdleSinceMs = 0;
  Serial.printf("[LINK] no live client - both methods open again (free=%u)\n",
                static_cast<unsigned>(ESP.getFreeHeap()));
}

void loop() {
  // The loop NEVER bails out on low heap. An earlier "aggressive heap guard"
  // returned here below 16 kB - a threshold above the 13-18 kB this car actually
  // runs at with both radios up - so the beacons stayed on while nothing consumed
  // the command path or pumped the sockets: the owner's "connects, then freezes".
  // The heap floors that remain live INSIDE the operations that allocate
  // (broadcast deferral, scan refusal, join retry), where refusing is honest and
  // reversible. Driving and the command path always run.
  // F-24: feed the loopTask watchdog every iteration.
  esp_task_wdt_reset();
  // U-106: refresh the flash-free crash breadcrumb (free-heap low-water + millis)
  // every pass so a crash always has a recent heap figure and timestamp.
  crashRtcHeartbeat();

  if (checkSwitchPressed()) {
    crashRtcMark("switch");
    modeManager.cycleMode();
  }

  // T-1 single command path: ALL commands (BT via auxComm_, primary via
  // comm_) are read line-by-line in ModeManager::run() and dispatched through
  // handleCommand() — mode tokens, REQ_STATE/STATE, SPD/SPD0, F/B/L/R/S.
  crashRtcMark("cmd");
  modeManager.run();
  esp_task_wdt_reset();

  ModeManager::Mode current = modeManager.getMode();
  if (current != lastMode) {
    // U-79: drive-mode changes no longer touch transports or the web layer.
    // The retired ESP_SER/ESP_CLI branches are gone with the modes themselves;
    // extraInfo refreshes every second from handle() regardless.
    lastMode = current;
  }

  // v2: the web layer is always available when its persisted transport switch
  // is ON. Do not pump Wi-Fi/HTTP/WS work in Bluetooth-only operation; the
  // Bluetooth transport and command/state path remain live independently.
  // 3.0.19: never pump Wi-Fi work while Bluetooth owns the link. radioOffForBt
  // takes the driver down, but webUp stays true, so handle() ran roadside
  // state machines - and the owed router rejoin - against a dead driver the
  // whole Bluetooth session. That is the router-only Bluetooth timeout. The
  // rejoin is re-armed by radioOnAfterBt() when Bluetooth leaves.
  if (webUp && !webServerComm.radioDown()) {
    crashRtcMark("web");
    webServerComm.handle();
  }

  // ===== U-79 / U-105: transport availability enforcement =============
  // The two persisted toggles (WIFICFG;WIFI / WIFICFG;BT) decide what may
  // broadcast; this loop forces reality to match every pass. A transport that
  // is ENABLED stays up no matter what the other transport is doing — the old
  // "one client on one transport powers the OTHER down" teardown is gone
  // (owner: *"both should be on and working at the same time if the user
  // wants"*). Both-off is clamped to Wi-Fi-on so the car can never vanish.
  // CRITICAL: Use portMUX ONLY for atomic state reads/writes, NOT for
  // transport operations which can block for hundreds of milliseconds.
  bool wifiEn = webServerComm.wifiEnabled();
  bool btEn = webServerComm.btEnabled();
  if (!wifiEn && !btEn) wifiEn = true;  // clamp: never both off
  // U-129: a park belongs to the both-methods posture. The moment the owner
  // turns one method off, no arbitration can own the link any more and the
  // parked sibling is that method's business again — the chains below raise it.
  if (!(wifiEn && btEn) && (btParked || wifiParked)) {
    btParked = false;
    wifiParked = false;
    webServerComm.setOtherLinkParked(false);
    linkIdleSinceMs = 0;
  }

  // U-129: decide who OWNS the link before the enforcement chain, so a parked
  // sibling is not immediately "started because it is down" by it.
  crashRtcMark("arbitrate");
  arbitrateLinkOwnership();

  // Field debug: one serial line on every link-state edge so a failed app
  // connect shows which side moved (or did not). No per-loop spam.
  {
    static bool sBtUp = false;
    static bool sBtClient = false;
    static bool sWs = false;
    static bool sSta = false;
    static bool sRadioDown = false;
    static bool sParked = false;
    const bool nowBtUp = btUp;
    const bool nowBtClient = btUp && btComm.connected();
    const bool nowWs = webServerComm.hasWsClients();
    const bool nowSta = (WiFi.status() == WL_CONNECTED);
    const bool nowRadioDown = webServerComm.radioDown();
    const bool nowParked = btParked || wifiParked;
    if (nowBtUp != sBtUp || nowBtClient != sBtClient || nowWs != sWs ||
        nowSta != sSta || nowRadioDown != sRadioDown || nowParked != sParked) {
      sBtUp = nowBtUp;
      sBtClient = nowBtClient;
      sWs = nowWs;
      sSta = nowSta;
      sRadioDown = nowRadioDown;
      sParked = nowParked;
      Serial.printf("[STATE] btUp=%d btClient=%d ws=%d sta=%d park=%d/%d "
                    "radioDown=%d heap=%u\n",
                    nowBtUp ? 1 : 0, nowBtClient ? 1 : 0, nowWs ? 1 : 0,
                    nowSta ? 1 : 0, btParked ? 1 : 0, wifiParked ? 1 : 0,
                    nowRadioDown ? 1 : 0,
                    static_cast<unsigned>(ESP.getFreeHeap()));
    }
  }

  // Deferred router rejoin after a Wi-Fi drop: give Bluetooth 8 s to connect
  // before the car gets busy rejoining the router. Cancel if Bluetooth connects.
  if (rejoinDeferred) {
    if (btUp && btComm.connected()) {
      rejoinDeferred = false;
      Serial.println("[LINK] deferred rejoin cancelled - Bluetooth connected");
    } else if (webServerComm.staJoinInProgress()) {
      // A rejoin already started (manual switch or boot) - nothing to defer.
      rejoinDeferred = false;
    } else if (millis() >= rejoinDeferredUntil) {
      rejoinDeferred = false;
      if (webServerComm.routerWanted()) {
        webServerComm.rejoinNetwork();
        Serial.println("[LINK] deferred router rejoin starting");
      }
    }
  }

  if (wifiEn && btEn) {
    // Both enabled: start whatever is down, idempotently. The own hotspot is
    // ALWAYS a way in (never parked, U-105) and a stored router is (re)joined
    // per boot_autojoin inside armBootAutoJoin().
    // P4: admission is about adding a SECOND LIVE client, not bringing a
    // parked transport back to standby. The web server remains up between
    // clients, so webUp alone would incorrectly refuse Bluetooth after a
    // Wi-Fi disconnect when the free heap is below the multi-link floor.
    const bool wifiClientLive = webServerComm.hasWsClients();
    const bool btClientLive = btUp && btComm.connected();
    bool shouldStartBt = false, shouldStartWeb = false;
    {
      TRANSPORT_POWER_ENTER_CRITICAL();
      shouldStartBt = !btUp && !btParked;
      shouldStartWeb = !webUp && !wifiParked;
      if (shouldStartWeb) webUp = true;
      TRANSPORT_POWER_EXIT_CRITICAL();
    }
    // Hold classic BT until the boot router join's first attempt resolves:
    // starting it mid-join drops the heap under the 32 kB STA floor.
    // Hold BT for ANY join in progress, not only the boot join (4WD4M 3.0.19).
    // Bounded: if a join stays busy longer than 8 s, start BT anyway so the
    // car is not unreachable over Bluetooth forever (2WD1M BT timeout fix).
    static unsigned long joinBusySinceMs_ = 0;
    const bool joinBusy = webServerComm.bootJoinBusy() || webServerComm.staJoinInProgress();
    if (joinBusy && joinBusySinceMs_ == 0) joinBusySinceMs_ = millis();
    if (!joinBusy) joinBusySinceMs_ = 0;
    const bool holdTooLong = joinBusy && (millis() - joinBusySinceMs_ > 8000);
    if (shouldStartBt && joinBusy && !holdTooLong) {
      shouldStartBt = false;
    }
    // P4: LINK ADMISSION — the FIRST link is never gated (a car with no way in
    // is worse than a car with one), the SECOND one is, because it is the one
    // that starves the run-time. Refusing leaves the incumbent link untouched
    // and latches the verdict for ;LINKCAP= / link_cap.
    if (shouldStartBt && wifiClientLive) {
      // A Wi-Fi client is still controlling the car, so Bluetooth is a second link.
      if (!webServerComm.admitSecondLink()) {
        shouldStartBt = false;
        Serial.println("[LINKCAP] Bluetooth held back - second link refused (heap)");
      }
    }
    if (shouldStartBt) {
      // U-110: btUp follows the REAL bring-up (see ensureBtAdvertising()).
      btUp = ensureBtAdvertising();
      if (btUp) Serial.println("[POWER] Bluetooth advertising (both transports on)");
    }
    if (shouldStartWeb && btClientLive) {
      // A Bluetooth client is still controlling the car, so Wi-Fi is a second link.
      if (!webServerComm.admitSecondLink()) {
        shouldStartWeb = false;
        // The optimistic `webUp = true` above is a lie now: put it back, or the
        // loop would think Wi-Fi is up and never retry it once the heap recovers.
        TRANSPORT_POWER_ENTER_CRITICAL();
        webUp = false;
        TRANSPORT_POWER_EXIT_CRITICAL();
        Serial.println("[LINKCAP] Wi-Fi held back - second link refused (heap)");
      }
    }
    if (shouldStartWeb) {
      webServerComm.beginAlwaysOn();
      webServerComm.armBootAutoJoin();  // own hotspot stays up
      Serial.println("[POWER] Wi-Fi up (both transports on)");
    }
  } else if (btEn) {
    // Wi-Fi transport OFF: the whole web layer is a deliberate stop (any live
    // WS/HTTP client was dropped by the owner's own switch, not by a
    // fault), while Bluetooth is the only transport and must be up.
    bool shouldStopWeb = false;
    {
      TRANSPORT_POWER_ENTER_CRITICAL();
      shouldStopWeb = webUp;
      if (shouldStopWeb) webUp = false;
      TRANSPORT_POWER_EXIT_CRITICAL();
    }
    if (shouldStopWeb) {
      webServerComm.stop();
      Serial.println("[POWER] Wi-Fi off - transport disabled (WIFICFG;WIFI;OFF)");
    }
    bool shouldStartBt = false;
    {
      TRANSPORT_POWER_ENTER_CRITICAL();
      shouldStartBt = !btUp;
      TRANSPORT_POWER_EXIT_CRITICAL();
    }
    if (shouldStartBt) {
      // U-110: btUp follows the REAL bring-up (see ensureBtAdvertising()).
      btUp = ensureBtAdvertising();
      if (btUp) Serial.println("[POWER] Bluetooth advertising (Wi-Fi off)");
    }
  } else {
    // Bluetooth transport OFF: stop the BT stack; Wi-Fi (own hotspot + the
    // stored router per boot_autojoin) is the only transport and must be up.
    bool shouldStopBt = false, shouldStartWeb = false;
    {
      TRANSPORT_POWER_ENTER_CRITICAL();
      shouldStopBt = btUp;
      shouldStartWeb = !webUp;
      if (shouldStopBt) btUp = false;
      if (shouldStartWeb) webUp = true;
      TRANSPORT_POWER_EXIT_CRITICAL();
    }
    if (shouldStopBt) {
      btComm.stop();
      Serial.println("[POWER] Bluetooth off - transport disabled (WIFICFG;BT;OFF)");
    }
    if (shouldStartWeb) {
      webServerComm.beginAlwaysOn();
      webServerComm.armBootAutoJoin();  // own hotspot stays up
      Serial.println("[POWER] Wi-Fi up (Bluetooth off)");
    }
  }

  // P6: the event ring follows the link transitions the branch above just
  // decided — one entry per up/down edge, bounded both ways. Called every
  // loop; it early-outs on no-change.
  trackLinkEvents(btUp, webUp);

  // P4/E1 (heap waterfall 6/6): BOTH transports are up at once - the state
  // issue 6 (the <14 KB BT+Wi-Fi reset) is about. Logged on the false->true
  // edge, so the line appears when the second transport finishes bring-up, not
  // every loop pass.
  if (wifiEn && btEn) {
    static bool heapwBothArmed = false;
    if (btUp && webUp) {
      if (!heapwBothArmed) {
        heapWaterfall(HEAPW_STAGE_BOTH);
        heapwBothArmed = true;
      }
      // P4: both links are genuinely up, so a refusal latched on an earlier
      // pass (when the heap was short) no longer describes this car. A sticky
      // verdict must never outlive the condition that produced it — otherwise
      // the app would keep telling the owner multi-connect is impossible while
      // it plainly exists.
      webServerComm.clearLinkCapRefusal();
    } else {
      heapwBothArmed = false;
    }
  }

  // U-95/F-79: back to idle. The phase marker set above (http-root) is cleared
  // HERE, at the end of a full loop pass, not at the end
  // of the operation. That ordering is deliberate: if the car dies in the
  // middle of any single pass, the record still names the operation it was in,
  // and clearing early would let a later hang inside the SAME pass be reported
  // as idle. One write per pass at most, and crashLogPhase() suppresses it
  // entirely when the phase did not change, so a parked car writes nothing.
  crashLogPhase("");

  // FACTORY;RESET asks for a real restart once the ack has gone out.
  if (factoryRestartAtMs != 0 && (millis() - factoryRestartAtMs) >= 1500) {
    Serial.println("[FACTORY] restarting car with default state");
    delay(50);
    ESP.restart();
  }
  // App RESTART request: give the RESTART;OK reply time to leave, then reboot.
  if (softRestartAtMs != 0 && (millis() - softRestartAtMs) >= 800) {
    Serial.println("[RESTART] restarting car on app request");
    delay(50);
    ESP.restart();
  }

  // T-7b/T-7c (2WD1M-car parity): prolonged BT disconnect → hard-restart the
  // BT stack; low battery (when a divider is wired) or critically low heap →
  // emergency motor stop.
  maybeCheckSupplyAndBTWatchdog();

  if (ESP.getFreeHeap() < HEAP_CRITICAL_BYTES) {
    static uint32_t lastHeapStopMs = 0;
    Serial.printf("[EMERGENCY] Low heap %u — stopping motors\n",
                  static_cast<unsigned>(ESP.getFreeHeap()));
    motor.drive(Action::STOP, 0);
    if (modeManager.getAutoControl()) modeManager.getAutoControl()->resetFall();
    if (millis() - lastHeapStopMs >= 250) {
      lastHeapStopMs = millis();
      delay(50);
    }
  }

  yield();
}
