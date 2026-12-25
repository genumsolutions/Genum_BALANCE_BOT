# TODO — Genum_2WD1M_CAR

## 2026-12-25 OPEN — Balance Bot link after BT + P-07 backlog

Full notes: `SESSION-2026-12-25-LINK-FIX.md`, `../../organize/docs/AI-HANDOFF-2026-12-25.md`.

- [x] **Device: BT disconnect -> join own hotspot (FW 2.0.2).** PASSED 2026-12-25
  20:49–20:52 (log `organize/logs/bot-serial-202-live-2026-12-25.log`): BT app
  disconnect -> BT parked -> `[WIFI] AP station joined` + `[DHCPS] client got IP
  192.168.245.2` -> app page loaded. FACTORY;RESET was sent after the test;
  bot restarted clean (saved routers cleared). One capture only; repeat on the
  router / phone-hotspot path in the P-07 work.
- [ ] **Phone hotspot end-to-end** — car accepts the phone hotspot as a STA like a
  router (stored/one-shot credentials); app finishes connect/verify cleanly.
  Progress 2026-12-25: app flow added in `ConnectivityTab.tsx` (Remote + Pro,
  byte-identical): Phone Hotspot mode now has Hotspot name/password fields
  (name remembered in AsyncStorage `genum.conn.hotspot`, password never
  stored); with Bluetooth linked, Connect sends ROUTERS;ADD + ROUTERS;USE to
  the car, closes Bluetooth, waits, then dials on the phone network (3 tries,
  `handleWifiConnect(undefined, "hotspot")`). Bot side needs no change (any
  SSID is accepted except its own AP). Typecheck + 219 connection tests pass in
  both apps. NOT device-tested; UI not seen on a phone. Check: phone hotspot
  must be 2.4 GHz; discovery on Android hotspot depends on NetInfo reporting the
  phone IP for the /24 sweep.
- [ ] **App Wi-Fi-use state** — when Wi-Fi is the active link, dim/disable/highlight
  the other method in Remote + Pro. `ConnectivityTab.tsx` byte-identical in both.
  No duplicate connect attempts, no stale "connecting" residue.
  Progress 2026-12-25: tab auto-switches to the live method; live Wi-Fi mode is
  highlighted from car truth (own AP -> Direct Car AP, phone hotspot -> Phone
  Hotspot, else Auto-Scan); other mode buttons dimmed + disabled; other method
  tab dimmed + disabled. Typecheck + 219 connection tests pass in both apps;
  committed + pushed (Remote `a346bbc`, Pro `5b5441b`); NOT seen on a phone.
- [ ] **AUTO display** — restore the previous balance-bot AUTO readout in the app
  and OLED mirror (dropped in the 2.0.0 merge).
  Progress 2026-12-25: restored in FW `2.0.3` and flashed (boot shows FW
  2.0.3, AUTO init, defaults); repackaged in `2.0.4` with boot log verified.
  AUTO registry row LIVE, AUTO command/token parser + CFG; strip, TEL;...
  telemetry frame in AUTO, ModeManager AUTO frame compose + netInfo_ kept
  apart, Oled_1_3.cpp AUTO dashboard (Kp/Ki/Kd/OFF/Angle/Speed/OUT),
  ParamsStore PID/offset persistence restored from HEAD. App OLED mirror needed
  no change (renders AUTO rows from TEL; and LIVE from CAPS). Gates 0 failures.
  Device test (OLED readout, app readout, TEL values) pending owner.
- [x] **OLED mirror + ESP remote** — verify they still work after the 2.0.0 merge.
  Check 2026-12-25 (code review, no device test): AUTO was broken on both in the
  2.0.0 merge (no `TEL;` frame, `CFG;`/`PID:`/`CAL:OFFSET`/`GET:PID` ignored,
  CAPS `AUTO:CS`); fixed in 2.0.3/2.0.4 and flashed. Owner ruling 2026-12-25:
  ESP_SER and ESP_CLI are retired. Resolved: (1) ESP remote `Genum_REMOTE_ESP32`
  now has 7 modes matching the cars (`4WD4M, PATH, OBS_US, OBS_IR, MAN, AUTO,
  2WD1M`), ESP_SER fallback + web-mode dashboard + joystick ESP_SER menu removed,
  old saved NVS mode migrated (`modeVer`); compiles clean on esp32 core 3.3.11;
  UNCOMMITTED and NOT flashed (needs USB/OTA); (2) bot `WebPage.h` restored from
  HEAD: title `Balance Bot`, AUTO panel + `TEL;` parsing; page gate PASS; (3)
  physical OLED header FW_NAME = "Balance Bot" OK; STATE/WS JSON fields present.
  Remaining: flash the ESP remote and device-test AUTO on OLED/remote/app.
- [ ] **Root ecosystem + CI/CD docs** — update root `README.md` / `RESUME.md` /
  `SESSION_LOG.md` / `prompt/2026-12-25.md` (done 2026-12-25 evening).
- [ ] **Bot cleanup** — remove stale build/donor leftovers only after owner says:
  `build_out_1013`, `build_out_1014`, `build_out_1015`, `build_out_fix`, `build_out`,
  `build`, `TSH`, `flash-2wd.sh`.
- [ ] **Push bot repo** only after the owner says the 2.0.2 build is stable.

## 2026-12-05 deferred servo/radio boot sequencing — DEVICE (3.0.8 flashed, rows pending)

Implements the boot power-margin option from the 2026-12-04 diagnosis. Firmware
marker 3.0.8.

- `applyBootState()` no longer attaches or centres the steering servo; it still
  restores mode/speed/trim/limit and stops the bridge.
- New `ModeManager::beginSteeringServo()` runs after Wi-Fi/BT bring-up; the motor
  bridge follows 250 ms later (setup now: radios → 200 ms → servo → 250 ms → motor).
- `SteeringServo::begin()` forces the first centre pulse; the old redundant-write
  guard swallowed it (`angle_` already 90), so the servo was limp at boot and its
  first load landed on the first steer command.
- Local build passed (core 4.0.0 / Huge APP: 1,835,546 B flash / 79,428 B RAM,
  zero warnings); contract and syntax gates pass.
- **Flashed 2026-12-05 (owner report).** The owner uploaded the current tree and the
  OLED shows `3.0.8`. That confirms the version only — no `/status` capture, reset
  reason or crash count came with it. Still owed: 307-2 (`/status` agrees), 307-3
  (boot sequencing holds), and 306-5 (rail measurement) before any motion row.
- **Flash-ready image (2026-12-05).** CI now publishes the compiled image: run
  `47490411594` at `52340c2` uploaded
  `2WD1M-firmware-52340c2aad…` (90-day retention) on arduino-cli 1.6.0 / core
  4.0.0 / Huge APP. Application 1,902,896 B (1,902,742 B of a 3,145,728 B slot,
  60%), RAM 81,456 B (24%). App SHA-256
  `d29f2ec47a1a2fd349ea185741bc32520d5ebfe878887199af05a11d844cc41d`, merged
  `b662fc22…dedcafbcff`. Staged in `.build/`; the 3.0.6 image moved to
  `.build-backup/`. Upload the app image at `0x10000` (NVS untouched) and check
  `/status` + OLED read 3.0.8 before trusting anything else. The 2026-12-05 upload
  was a workstation build, so the flashed file has no recorded hash — flashing this
  artifact is what makes the next session hash-checked.

## 2026-12-04 brownout + motor/steering — DEVICE (source diagnosis done; bench blocked)

Source diagnosis and the executable bench rows live in
`../../organize/todo/2026-12-04-2wd-brownout-and-motion.md`; rows 306-6..306-14 in
`DEVICE-TESTS.md` now cover motor/steering motion. Firmware contract and webpage-JS
gates pass on the current tree (`0` failures).

- No serial port was present on the diagnosis machine, so no rail was measured and no
  motor/steering command was sent. Nothing here is device-verified (F-61).
- Boot order source fact: `applyBootState()` energises and centres the steering servo
  immediately before the Wi-Fi AP+STA bring-up, with no settle delay. The motor bridge
  is deferred 500 ms, but the servo is not.
- Motion path source fact: every `SPD`/`SERVO`/`S` applies steering first, then the
  motor ramp; the reported reset happens where servo current and motor inrush overlap.
- The flight brownout detector is already at the most tolerant level (`SEL_0`, ~2.43 V)
  and there is no battery-divider low-voltage stop (`VOLTAGE_MONITOR_PIN` unwired), so
  the firmware cannot see a sagging pack.
- Working tree note (updated 2026-12-05): both trees are clean, and the
  `L298NControl.cpp` ramp-retarget change is committed (2WD1M `9ef259f`,
  4WD4M `6f3dd0d`). This tree now has a current flash-ready image (below); the
  4WD4M `.build/` image is still the pre-3.0.8 one, so its tree must be rebuilt
  from HEAD and its new hash recorded before that car is flashed —
  `../../organize/todo/2026-12-04-2wd-brownout-and-motion.md` §7.
- Do not steer or drive until the 306-5 rail gate passes; never disable brownout
  detection.

## 2026-12-01 bench round — DEVICE (3.0.6 flashed, acceptance pending)

Owner flashed 3.0.0 on both cars and saw no change; that is correct — since the tree restore the
only source diff is the `FW_VERSION` string (`git diff 425afaf..HEAD -- '*.cpp' '*.h' '*.ino'` is
`Config.h` only). Assessment, evidence and the requirement register:
`../../organize/todo/2026-12-01-link-round.md`; new invariants 16–21 in `FAILSAFE.md`.

Bench findings this round: (1) the own hotspot is visible but the phone cannot join; (2) over
Bluetooth the car shows connected while the app never sees a link and controls stay locked;
(3) neither side notices a disconnect; (4) the two trees must stay one codebase.

Root cause in this tree: `BluetoothComm::connected()` proved liveness only through a successful
write, so an attached-but-dead socket reported connected forever, parked the AP and pinned LINKCAP
at 0. **Fixed in source (3.0.1):** the window opens at attachment and is fed by a byte in either
direction (`BT_SPP_STALL_MS`, 6 s); one final STATE is sent on the loss edge; `LINK_OWNER_HOLD_MS`
is 250 ms; and `markFirmwareVersion()` no longer erases the saved router on a version change.
Compiled clean. Status stays `WIP` until flashed and confirmed on the car (F-61).

### 3.0.6 update (2026-12-02)

- Firmware marker is 3.0.6 in `Config.h`; source contracts, webpage JS and
  syntax gates pass locally, and GitHub Arduino CI run `46734061117` passed
  for commit `6fa06d2`.
- 3.0.6 was flashed to the known board ESP32-D0WDQ6 `08:f9:e0:e3:75:58` on
  COM5 at 115200; esptool hash-verified every written segment. NVS was not
  erased. The application is at `0x10000`.
- The earlier boot record still reports `BROWNOUT` with crash count 4, so the
  supply fault is unresolved. Do not steer or drive until the servo/motor rail
  is measured; do not disable brownout detection.
- Still owed: `/status` and OLED must read 3.0.6, then run the BT/Wi-Fi
  handoff and reconnect rows. Upload verification alone is not acceptance.
- Flash-ready cold build (core 4.0.0 / Huge APP) on 2026-12-02:
  1,835,402 B program storage (58%), 79,428 B RAM (24%). Application SHA-256
  `66e7602e73ec2a666977680a5df3889654bdedc163fc48a06da6a79d514ffc72`;
  merged image SHA-256
  `5505a31d16e86b69d10395223984b4a8b6560526013ae1ffe2beede4c58fe8d8`.
  Artifacts are in `.build/` (gitignored, local).

## 2026-11-27 U-143 — WIP (not flashed)

Owner audit round, both cars. Findings and evidence live in
`../../organize/todo/2026-11-27-owner-audit.md`. Two defects fixed in this tree (2.0.5):

- **U-143a** `FACTORY;RESET` now resets the live webpage setting (`pageOff_ = false`).
The wipe removed the NVS key but left the RAM flag, so a muted page stayed muted
until the next power cycle — one setting that did not return to its default.
- **U-143b** the boot OLED join row now requires `bootAutojoin_`: with "remember
last router" OFF the panel shows the own hotspot instead of naming a saved router
the car is deliberately not joining.

**U-144 (same day, 2.0.6):** residue pass only — stale `BT ↔ SERVER` header, the
retired `ESP_CLI` page note, the auto-join-OFF claim in the wipe comment, dead
`KEY_TRIM`/`KEY_STEER_LIMIT` literals, and a wrong `BT` in the boot-defaults log.
No behaviour change.

Gates: contract 0 failures, webpage-js all PASS, syntax 10/10, real compile
1,901,870 B flash / 81,456 B RAM with 0 warnings. Flash + the device round are
still owed, so this stays `WIP`.

## 2026-11-26 device round — OPEN

First on-car test of 4.0.0. The cross-repo queue is `../organize/todo/2026-11-26-device-test.md`:
T2 (neither Bluetooth nor Wi-Fi links — the core-pin/drift branch is CLOSED 2026-11-26; both trees
pin core 4.0.0 and `BluetoothComm.*` differ only in comments, so capture the boot log / stale NVS
next), T4 (boot to last router), T9 (state survives power cycle), T10 (reset also clears the DB —
firmware half done), T6 (motor lag/jitter), T7 (page D-pad position — code done, unflashed), T5
(port every 4WD4M fix here). The 2WD1M tree is a clone: unexplained drift from the 4WD4M tree is
itself a bug.

**T3 as landed here:** `ModeManager::resetHeldDriveState()` is the single definition of "back to
boot defaults" for held drive state, called by `onLinkLost()` (the `isConnectedNow()` true→false
edge in `checkFailsafe()`) and by `factoryResetState()` (`FACTORY;RESET`). Speed drops to
`MIN_SPEED`, the servo centres, the drive is stopped in the same loop (`runsAutonomous` exempt,
like the failsafe), and the panel repaints idle in that tick without waiting for the 1 s broadcast
or asking `hasWsClients()`. Trim is not cleared on a drop (it is persisted calibration, T9) — only
the factory wipe clears it. Code only — **not flashed**, so the acceptance is unproven.

**T4 as landed here:** `loadStoredWifi()` defaults `boot_autojoin` to **true**, `FACTORY;RESET`
restores that default (and still cannot hop — the wipe clears `storedSsid_`), and the boot-join
OLED row now shows `AP:<ssid>,joining <n>s`. The gate literal, the companion page check and
mutants M127–M129 were inverted with the code (rule id `boot-hop-off` kept so the mutants still
resolve).

**T10 as landed here:** `FACTORY;RESET` now reaches `ModeManager::factoryResetState()` from the
`.ino` system hook (keyed on the `FACTORY;CLEARED` reply) so the panel and RAM land on defaults in
the same tick. **Not flashed.**

## Phase 0 — repo baseline + rename (2026-09-28) — DONE
- [x] **P0-1** fresh copy from donor 1.8.4 (`d0bf8c0`) via `git archive` — no `.git/`, no
      `secrets.h`, no `build/`, donor TRACKS not carried
- [x] **P0-2** rename: `Genum_4WD4M_CAR.ino` · FW_NAME `2WD1M Car` · FW_VERSION `1.0.0` ·
      BT `4WD CAR` · AP `4WDCar_Wifi` · AP subnet 192.168.245.1/24 · CI workflow name ·
      header comments · `storyboard.md` · `secrets.h.example` · `.gitignore`
- [x] **P0-3** fresh `Readme.md` (v2 architecture, identity table, donor lineage)
- [x] **P0-4** `TRACKS/` skeleton (this folder)
- [x] **P0-5** rename sweep CLEAN (grep: zero `Genum_WIRELESS_CAR`/`WirelessCar_Wifi`/
      `WIRELESS CAR`/`192.168.244` outside storyboard history notes)
- [x] **P0-6** git init + baseline commit **`ac1a9c8`** (main, root commit; 30 files; secrets.h
      NOT tracked — verified)
- [x] **P0-7** Gate G0: **PASSED twice** — local `arduino-cli` (huge_app) **1,742,066 B (55%) /
      69,516 B (21%) RAM** + CI run `36376315823` **GREEN: 1,742,018 B (55%)** (run
      `36376298563` failed on the root commit — deltas-report needs a parent; one-time
      fresh-repo artifact, recorded here so it never reads as a regression)

## Phase 1 — v2 re-architecture — DONE 2026-09-28 (commit `a48705e`, CI GREEN)
- [x] **P1-1** drive 4WD4M over BOTH transports: the WIRE source already passed the drive gate;
      the real blocker was transport ROUTING — fixed by permanent wiring (comm_ = web,
      auxComm_ = BT, no mode-based swap) + unconditional `handle()` + always-on servers.
      Queued web lines now drain as WIRE source (was default-source echo).
- [x] **P1-2** `WebServerComm::beginAlwaysOn()` — AP + HTTP :80 + WS :81 up at boot, never
      stopped; `handle()` unconditional; WIFICFG stores + rejoins WITHOUT switching modes;
      own-AP reserved entry always listed; `connected()` transport-honest (WS clients or
      joined STA — broadcasting AP alone is not a link).
- [x] **P1-3** `ESP_SER`/`ESP_CLI` → CS in the registry (CAPS announces; tokens still toggle,
      car renders COMING SOON, WiFi truth rides extraInfo_ on those frames).
- [x] **P1-4** setup commands over AP WS: works via WS → `handleCommand(…, WIRE)` → system
      hook (was already valid; verified + kept; `REQ_STATE`/`REQ_NETW` broadcast live).
- [x] **P1-5** failsafe/safe-stop unchanged (2 s silence, `S`/`SPD0`/`ESTOP` universal,
      link-loss safe-stop now correct on BOTH transports — `isConnectedNow()` = any link up);
      boot restore REFUSES retired (CS) modes → donor-NVS ESP_SER state cannot boot the
      refit testbed into a stub. Boot splash v1.0.0 verify = device round T0.
- [x] **P1-6** compile size: local **1,742,162 B (55%) / 69,516 B (21%)** · CI run
      `36377627226` **1,742,098 B (55%)** — +64 B over baseline for the whole v2 change.

## Phase 2 — app integration (BLOCKED on Phase 1; app repo, OTA-safe steps)
See `guide/PLAN-2026-09-28-4WD4M-CAR-REFERENCE-DESIGN.md` § Phase 2.

## Phase 3 — device verification round (BLOCKED on Phase 1 + bench)
See `TRACKS/DEVICE-TESTS.md` round 1.

## Phase U-96 follow-up — 2026-10-06 — DONE
- [x] **U-96a** fix the BROKEN BUILD: `WRITE_PERI_REG` on a brownout symbol that does not
      exist on core 3.3.x (`Genum_4WD4M_CAR.ino`). Two commits in a row had guessed a symbol
      wrong (`c3c29e6` then `d34b52c`); neither built. Removed — see FAILSAFE #12 for why it
      cannot be done, and why the old comment's polarity was inverted.
- [x] **U-96b** `#error` guard pinning `CONFIG_ESP_BROWNOUT_DET_LVL == 0`, so a future core
      bump that changes the default fails the BUILD instead of silently reintroducing
      spurious resets.
- [x] **U-96c** close the gate blind spot: `tools/check-firmware-syntax.ps1` now sweeps the
      `.ino` (was `-Filter *.cpp`) and **refuses to pass if it finds no `.ino`**. Proven to
      fail on a deliberately broken sketch, not merely to pass — see FAILSAFE #13.
- [x] **U-96d** app: surface the U-95 restart record. The car already sent
      `reset_reason`/`boot_count`/`crash_count`/`last_crash_phase`/`last_crash_heap` on
      `/status`; the app parsed `free_heap` from the same object and dropped these. Now
      parsed + shown as a "Restarts" row. **No firmware change was needed** — this was
      purely an app-side blind spot.
- [x] **U-96e** OWNER: flash main and confirm. Gates green / builds green on your toolchain. (Local gates: syntax 10/10, mutate-gates PASS, webpage-js PASS, relay-contract PASS - 2026-10-08)
- [x] **U-96f** align core versions: the local gate runs **3.3.12**; `arduino-ci.yml` pins
      **3.3.11**. They are not proving the same thing. Low risk, worth settling.
      **Settled 2026-11-20 at 4.0.0** — the core the core-4.x classic-BT fix targets. The
      syntax gate's `$coreV` and the workflow pin move together from now on.
- [ ] **U-96g** the reset LOOP itself is still uncured. U-95 made it *observable*, nothing
      more. First read after flash: `/status` → restart record, or the app's Restarts row.
      If `crash_count` is climbing, `reset_reason` + `last_crash_phase` name the culprit —
      `http-root` and `relay-tls` are the two known suspects.
- [ ] **U-96h** `RELAYCFG` has ZERO app surface (firmware U-94 Phase 2 has it; the app has no
      hit for the string). Deliberate today — the `armed-handshake` gate blocks the relay by
      design until the relay service is deployed + `RELAY_HOST` is set. **Do not unblock it.**
- [x] **U-96i** the version handshake now exists, both repos (2026-10-11). The car's `/status`
      carries `"fw":"<FW_VERSION>"` (`3168cac`, pinned by the `status-fw` gate rule + mutants
      M66/M67 — the slot must exist AND be fed from FW_VERSION in its argument position). The
      app parses it into `telemetry.fwVersion`, passes it to `syncCrashReport` (the fleet
      table's `fw_version` was previously always `""`), and the `statusJson.fw` mislabel that
      carried the BOARD ID is fixed (`25e72a9`). The bundled catalog row is now a commented
      model fact (1.2.4), not a claim about a live car. Source-level only — F-61; the
      handshake is proven by gates, not by a device. NOTE: pre-1.2.5 cars send no `fw`, so
      the app treats absent as unknown until the owner flashes.

## Sweep — scan removed from the car's own page (2026-10-09) — DONE
- [x] **owner** the car's own page no longer offers a scan. The network table, its Scan
      button, the `lastScanSig` diff gate and both `.nets` CSS blocks (portrait + the
      landscape seam move) are gone (`78b15e9`, `fb218dc`, and this sweep). The router
      dropdown is now the page's only network control; the saved-router registry, the
      protocol and the app's scan are untouched.
- [x] **gate** `page-net-table` is retired. `page-router-dropdown` was vacuous (its only
      assertion was `rSel` truthy, and the sandbox manufactures an element for any id), so
      it now asserts the dropdown's markup and the wired commands against the page source:
      `ROUTERS;USE` on select, `WIFICFG` save on Add, `ROUTERS;DEL` on Delete, and the two
      `__add__`/`__delete__` option branches.
- [x] **harness** the five orphans left by the scan removal (M56-M62, still labelled
      `page-net-table`) are re-aimed at `page-router-dropdown`; the full harness runs green.
- [x] **OLED** the dead `modeHasDash` member (dangling since the drive-dashboard assignment
      was dropped) is removed. The unreachable ESP_SER drawing block is retained; the file
      header comment was corrected to say "retained", matching the in-code note.
- [x] **decision** the app still sends `ROUTERS;SCAN`; the page keeps the
      `STARTED`/`BUSY`/`CANCELLED` reply notes so a scan the app fires is still narrated on
      the page. Firmware scan is unchanged.
