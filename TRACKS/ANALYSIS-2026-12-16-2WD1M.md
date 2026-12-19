# 2WD1M Car — Technical Analysis (2026-12-16)

Scope: hardware, power, firmware flow, failure history, root causes, and the
3.0.26 re-apply plan. Sources: owner reports, serial logs 2026-12-16,
`TRACKS/DEVICE-TESTS.md`, `TRACKS/CHANGELOG.md`, source at `v3.0.23` and the
reverted 3.0.24/3.0.25 commits (`backup-3.0.25-pre-rollback`).

---

## 1. Hardware and wiring

Owner-confirmed build (2026-12-15):

| Part | Detail |
|---|---|
| Chassis | 2WD with ball bearings |
| Controller | ESP32 DevKit (ESP32-D0WDQ6 rev v1.1, MAC `08:f9:e0:e3:75:58`) |
| Motor driver | L298N, one channel used for **one BO rear drive motor** |
| Steering | 1 hobby servo, signal on GPIO 27 |
| Buck | LM2596 set to **5.35 V** |
| Display | 1.3" monochrome SH1106 OLED, I2C |
| Mode button | Push button on GPIO 33 |
| Battery | **One 2S pack** (2 x 3.7 V cells in one holder) |

### Pin map (from code)

| Signal | ESP32 pin | Source |
|---|---|---|
| L298N ENA (PWM) | 25 | `L298NControl.cpp` |
| L298N IN1 / IN2 | 16 / 17 | `L298NControl.cpp` |
| Steering servo signal | 27 (D27) | `Config.h` `SERVO_PIN` |
| OLED SDA / SCL | 21 / 22 (I2C default) | `Oled_1_3.cpp` (`U8G2_SH1106_..._HW_I2C`) |
| Mode toggle button | 33 | `Config.h` `SWITCH_PIN` |
| (defined, unused on this car) IN3 / IN4 / ENB | 18 / 19 / 26 | `L298NControl.cpp` (two-motor driver code, 2WD1M drives one motor) |

### Power tree (owner-confirmed)

```
2S pack (2 x 3.7 V)
  |---> L298N (motor supply)
  |---> LM2596 buck, 5.35 V out
           |---> ESP32 (5 V / VIN)
           |---> Steering servo (5 V)
  OLED powered from the ESP32 side (per owner note)
```

All grounds shared. There is **no separate supply for the servo** and **no
large reservoir capacitor** recorded anywhere yet. This is the 306-5 suspect.

### Power observations already known

- 3.0.8 added the servo slew limit after a BROWNOUT when steering and throttle
  overlapped (servo stall/holding current + motor ramp on the same rail).
- 3.0.24/3.0.25 bench: `BROWNOUT` resets while idle with both links up at
  ~25 kB free heap, and on drive + steer. Crash count rose 54 -> 89 -> 93.
- Rail test 306-5: steps 1-4 pass; step 5 (combined load) open. No voltmeter
  on site yet. Do not disable brownout detection.

---

## 2. Firmware structure (3.0.23 base)

| File | Role |
|---|---|
| `Genum_2WD1M_CAR_NEW.ino` | setup + loop, link arbitration (Wi-Fi vs BT), failsafe timer feed, crash breadcrumbs |
| `ModeManager.cpp/.h` | mode registry, command dispatch (`handleCommand`), failsafe, STATE/CAPS/NETW broadcast, OLED status |
| `TwoWD1M.cpp/.h` | 2WD1M drive model: `SPD<±255>`, `SERVO<0..180>`, `S` stop+centre |
| `L298NControl.cpp` | LEDC PWM motor driver (20 kHz, 8-bit), speed -> duty ramp |
| `SteeringServo.cpp` | LEDC timer 1 / ch 2, 50 Hz, 500–2500 µs, slew limit under motor load |
| `WebServerComm.cpp/.h` | AP/STA Wi-Fi, WebSocket + HTTP, own-AP, router list, radio off/on for BT, **command queue (8 lines x 128 B)** |
| `BluetoothComm.cpp/.h` | Classic Bluetooth SPP (`2WD1M Car`, PIN 1234) |
| `CommInterface.h` | common transport interface (read/write/connected) |
| `WebPage.h` | car web page (HTML + JS) |
| `Oled_1_3.cpp/.h` | SH1106 dashboard |
| `ParamsStore.cpp/.h`, `CrashLog.cpp/.h` | NVS `botcfg`, RTC crash records |

### Command path

```
Page (WS)  ─┐
App (WS)   ─┼─> WebServerComm queue (8 x 128 B) ─> ModeManager::run()
HTTP /move ─┘                                         |
Bluetooth SPP ─> auxComm_ ────────────────────────────> ModeManager::handleCommand()
                                                           |
                                                           v
                                                 TwoWD1M::handleCommand()
                                                           |
                                        applyDrive(): servo D27 + motor via L298N
```

- Tokens: `SPD<n>` (-255..255; 0 = stop), `SERVO<n>` (0..180, centre 90),
  `S` (stop motor + centre servo), `#<speed>` (100..255), mode tokens, `TRIM`,
  `STEER`, `TRIPRESET`, `REQ_STATE`, `REQ_NETW`, `WIFICFG;...`, `ROUTERS;...`.
- `SPD` magnitude is clamped to `MIN_SPEED=100..MAX_SPEED=255`.
- Steering is clamped to ±`steerLimit` (10..60, default 30).
- **Failsafe**: `FAILSAFE_TIMEOUT_MS = 2000`. No accepted drive command for 2 s
  -> stop.
- **Slew limit**: when motor demand is >= 60 % duty, the servo moves at most
  2 deg per 10 ms (200 deg/s). Deliberate power protection from 3.0.8. It makes
  steering feel slow at high throttle.

### Link arbitration (unchanged since 3.0.23)

- Both links on by default. Wi-Fi owns the link when a WS client is live or a
  router join is running; then Bluetooth is stopped.
- Bluetooth owns the link when an SPP client is connected; then the **Wi-Fi
  radio is turned OFF** (`radioOffForBt()` -> `suspendAP()` ->
  `WiFi.mode(WIFI_OFF)`).
- When nothing is live for `LINK_OWNER_HOLD_MS = 250 ms`, the parked side is
  reopened (`radioOnAfterBt()` -> `startOwnAP()` + resume + owed rejoin).
- Heap observed at boot ~182 kB; both links up ~21–25 kB; Wi-Fi owner ~123 kB;
  BT owner ~81 kB.

---

## 3. Version history and revert

| Version | State |
|---|---|
| **3.0.23** (`v3.0.23`, tag 1428dc6) | Connections verified by owner 2026-12-16: external router, Bluetooth, own hotspot all work. Car currently runs this. |
| 3.0.24 | One-control lock + page 50 ms timers. Owner bench: fixed lock/lag partly, restarts remained (brownout). |
| 3.0.25 | Unified 2WD1M state, latest-wins queue, per-client lock. Bench never completed: BT/Wi-Fi connect froze+restarted (PANIC in Wi-Fi AP start + BOD loop). |
| **3.0.26** (this build) | 3.0.23 code + the reviewed control fixes from 3.0.24/25 re-applied on top. Radio/BT code untouched. |

Revert: main `3cddd4e` (reverts of 156f334 and 69dc135). Old commits kept on
branch `backup-3.0.25-pre-rollback`.

---

## 4. Failure analysis

### F1 — Page forward stops when steering is pressed (and reverse)

- Cause: page throttle pad sent single letters `F`/`B`; steering pad sent
  `SERVO<angle>`. `F`/`B` go to the generic motor path and do not set the
  2WD1M signed `SPD` state (`TwoWD1M::speed_` stays 0). The next `SERVO`
  command runs `applyDrive()` with `speed_ == 0` -> motor STOP.
- Also the page's throttle release sent `S`, which in 2WD1M stops the motor
  AND centres the servo; steering release sent `SERVO90` only.
- Fix (3.0.26): page throttle sends `SPD<currentSpeed>` / `SPD-<currentSpeed>`
  and releases with `SPD0`; steering stays `SERVO<angle>` and releases
  `SERVO90`; the steering-centre pad sends `SERVO90`. Server also maps legacy
  single-letter `F`/`B` to `SPD±speed` so a cached old page still works.
- Status: **in 3.0.26, needs bench test.**

### F2 — App drive is not locked while the page drives

- Cause: page and app both arrive over Wi-Fi (`CmdSource::WIRE`); there was no
  per-client identity, so no lock was possible.
- Fix (3.0.26): queue records the WS client number (HTTP = `0xFE`, BT =
  `0xFF`); `ModeManager` one-control lock: first drive client owns the car,
  other clients' drive tokens are ignored with "Cmd Ignored (other control)".
  `S` / `SPD0` from any client stops and frees the lock; 2 s failsafe silence
  also frees it. Trim/steer-limit tokens from the non-owner are ignored too.
- Status: **in 3.0.26, needs bench test.**

### F3 — App steering slow, commands lag, keep running after release

- Causes:
  1. Page used one shared 300 ms hold timer: pressing the second pad killed
     the first pad's resend.
  2. Web queue (8 slots) took one line per loop and refused new lines when
     full. At two pads held (~66 cmd/s) the newest lines (including stop) were
     dropped; old drive lines kept refreshing the failsafe.
  3. Every WS command got a JSON ack back, doubling WS traffic under held pads.
- Fix (3.0.26): page throttle and steering use separate 50 ms timers; queue is
  latest-wins for `SPD`/`SERVO` (keeps only the newest per line type, stop-all
  purges queued drive/steer lines and is kept), drive/steer acks are skipped.
- Note: the servo slew limit (>= 60 % duty -> 2 deg / 10 ms) still makes
  steering slower at high throttle. That is deliberate power protection, kept
  until 306-5 is fixed.
- Status: **in 3.0.26, needs bench test.**

### F4 — Long drive + steer / fast presses restart the car (306-5)

- Cause: **BROWNOUT**. Serial shows `E BOD: Brownout detector was triggered`
  and boot records `reason=BROWNOUT` with a rising counter. It is a power
  problem (one 2S pack + LM2596 5.35 V feeding ESP32 + servo in parallel, plus
  the L298N on the same pack), not a firmware crash.
- Firmware cannot fix it. Do not disable brownout.
- Fix path: charge the pack; check LM2596 stays near 5.35 V under load; add
  bulk capacitors (about 470–1000 µF) on the 5 V rail near ESP32+servo and on
  the motor supply at L298N; if it still sags, give the servo its own 5 V
  supply (common ground) or use a stronger pack.
- Status: **OPEN (306-5). Owner has no voltmeter; serial log is the judge.**

### F5 — 3.0.25 froze and restarted on Bluetooth/Wi-Fi connect

- Observed log (2026-12-16 ~11:21–11:28):
  - BT connect -> `own AP parked`, `Wi-Fi radio OFF`, `spp-connected`,
    `E (86797) wifi:timeout when WiFi un-init, type=13`.
  - 53 s later PANIC #85 (Core 0, LoadProhibited, EXCVADDR 0x2c):
    `wifi_softap_start <- _do_wifi_start <- wifi_start_process <-
    ieee80211_ioctl_process <- ppTask`.
  - Then idle BROWNOUT resets #86..#93 about every 40–50 s.
- Reading: the crash is in the Wi-Fi driver while starting the own AP after
  the radio was turned off with `WiFi.mode(WIFI_OFF)`. That code path is
  **unchanged since 3.0.23**. The `wifi:timeout when WiFi un-init` line is a
  warning sign worth watching on BT connect in any version. It may be a latent
  ESP32 driver race, triggered more easily on 3.0.25 (heap/timing), and why
  3.0.23 passed the owner's connection check.
- What we did: rolled back to 3.0.23 (owner confirmed all three connection
  modes work); 3.0.26 keeps the radio/BT code byte-identical to 3.0.23.
- Risk: still latent in 3.0.26. Watch the serial log on BT connect for
  `timeout when WiFi un-init`. If it appears again, the next fix is in
  `radioOffForBt()`/`radioOnAfterBt()` (e.g. avoid the full `WIFI_OFF` race,
  or re-init the Wi-Fi stack cleanly before `startOwnAP()`), with its own
  bench test of all three connection modes.
- Status: **latent; monitor on 3.0.26 bench.**

---

## 5. What 3.0.26 changes (diff vs v3.0.23)

Files touched: `CommInterface.h`, `ModeManager.cpp/.h`, `WebPage.h`,
`WebServerComm.cpp/.h`, `Config.h` (version), `Readme.md`.
Radio/BT/AP/WS server setup code is not changed. Functional changes:

1. Page: `SPD±speed` / `SPD0`, `SERVO<deg>` / `SERVO90`; separate 50 ms
   timers; `currentSpeed` tracked from car state and slider; steering-centre
   pad sends `SERVO90`.
2. ModeManager: legacy `F`/`B` mapped to `SPD±speed`; per-client one-control
   lock; stop (`S`, `SPD0`) frees the lock; failsafe silence frees the lock.
3. Web queue: per-line client id; latest-wins `SPD`/`SERVO` per client;
   stop-all purges queued drive lines; drive/steer acks skipped.
4. `CommInterface`: `lastCommandClient()` virtual (default `0xFF`).

Build/gates for 3.0.26: webpage JS gate PASS, contract gate PASS (0 failures),
arduino-cli compile exit/see log, image saved under `organize/builds/2wd/`.

---

## 6. Bench test plan for 3.0.26 (wheels up, full pack, USB log on COM3)

Order matters: connections first, then control rows, then power.

1. Flash app-only at `0x10000` (MAC `08:f9:e0:e3:75:58` check first).
2. Boot clean, mode 2WD1M, AP up, join router, BT up, no PANIC/BOD.
3. Connection checks: own hotspot opens page; external router page works;
   Bluetooth app connects; switch between them 2–3 times. Serial: no
   `timeout when WiFi un-init` line; no crash.
4. Page only: hold FWD (motor runs), press+hold LFT/RHT while FWD is held ->
   steering turns and motor keeps running; release steering -> servo centres,
   motor keeps running; release throttle -> motor stops. Repeat backward.
5. Page + app lock: hold page FWD, press app D-pad -> OLED "Cmd Ignored";
   release page (stop), then app drives fine. And the reverse.
6. App: hold drive pad, release -> stops within ~1 pad release; fast repeated
   taps -> no lag/stuck.
7. Power (306-5): long drive + steer (300 s) with serial monitor. Any
   `BROWNOUT` = 306-5 still open (power fix needed, not firmware).
8. If any row fails or connections break: STOP and tell the owner. Rollback
   image 3.0.23 is saved as `organize/builds/2wd/Genum_2WD1M_CAR_NEW.ino.bin`;
   source rollback is `git revert` of the 3.0.26 commit.

---

## 7. Toolchain note (moved C: -> D:, owner 2026-12-16)

Owner rule (2026-12-16): big files stay on D: or E:, never fill C: (see
`BIG-FILES-ON-D.md` at the workspace root and `D:/DevCache/LOCATION-NOTE.txt`).
Old C: paths stay as junctions to the D: folders; do not delete the junctions.

- Arduino CLI: `C:/Users/caspe/AppData/Local/Temp/acli2/arduino-cli.exe`.
- Real Arduino data (esp32 **core 4.0.0**, esptool 5.3.1):
  `D:/DevCache/Arduino15` (reached through the C: junction).
- Another Arduino data tree with only core 3.3.12 sits at
  `D:/Tools/FreebuffHome/AppData/Local/Arduino15` - **do not use it** for the
  car build, it is a different Wi-Fi/BT stack than the verified 3.0.23 image.
- Working build command (from this machine):
  `arduino-cli --config-file organize/tmp-cli-d.yaml compile --fqbn
  esp32:esp32:esp32:PartitionScheme=huge_app --build-path <sketch>/.build
  <sketch>` where `organize/tmp-cli-d.yaml` sets
  `directories.data: D:/DevCache/Arduino15`.
- The C: `Arduino15/packages` junction gave a transient "following symlink"
  error during the move; use the D:/DevCache path directly as above.

## 8. Drive + steer together on 3.0.23 (owner report 2026-12-16 evening)

Owner report on the reverted 3.0.23 build:
- App: with the rear motor running, steering moves too slow.
- Car page: with the rear motor running, pressing steering stops the motor;
  they never work together.

### 8.1 App: steering slow while the motor runs (car-side cause, not app)

- `Config.h` 3.0.8 power budget: `SERVO_SLEW_TRIGGER_DUTY_PERCENT = 60`,
  `SERVO_SLEW_STEP_DEG = 2`, `SERVO_SLEW_STEP_MS = 10`.
- `TwoWD1M::applyDrive()` calls `setMotorDemandPercent(mag)` first. With the
  default speed 230 the demand is 90%, above 60%, so the limit is armed.
- `SteeringServo::driveAngle()` (motor demand >= 60%) does not write the
  angle at once; it only sets `target_` and calls `service()`.
  `ModeManager::run()` calls `serviceSteering()` each pass, which walks the
  horn 2 deg per 10 ms (max 200 deg/s; 30 deg takes >= 150 ms, plus servo
  load and rail sag while the motor runs). With the motor stopped (demand 0)
  `driveAngle()` writes the angle immediately, so steering looks instant.
- Mapping mismatch: `setMotorDemandPercent()` maps speed 100..255 to
  39..100%, but the motor duty floor is 60% (`MOTOR_MIN_DUTY_PERCENT`).
  At SPD 100..152 the slew is not armed even though the bridge is at 60%+.
- App side checked (`genumsolutions-app` / `genumsolutions-remote`
  `useControlHub.ts`, `DriveControls.tsx`): throttle sends `SPD±<speed>` on
  its own lane, steering sends `SERVO<angle>` on its own lane; releasing
  throttle sends `SPD0` only, releasing steering sends `SERVO90` only. The
  100 ms per-lane cadence + 500 ms keepalive (commit `5e0997f` Pro,
  `b7c2938` Remote) is already on main. No app bug found and no app change
  needed for this symptom; the horn speed is set by the car firmware.
- Resolve (car side, needs owner OK): raise the slew rate (e.g. 2 -> 6 deg
  per 10 ms), or arm the limit only during the 250 ms motor ramp and not in
  steady drive, and map the trigger to the real duty (`mapSpeedToDuty`).
  The slew exists to stop a brownout when servo + motor ramp coincide (306-5
  step 5 is still open), so bench with wheels up, charged pack and serial
  log first; watch for `BROWNOUT`.

### 8.2 Car page: steering stops the running motor (car-side page script)

- `WebPage.h` (3.0.23) throttle buttons send the letters `F` / `B` / `S`.
  In 2WD1M mode the letter branch drives the motor with `ModeManager::speed_`
  and never sets `TwoWD1M::speed_`, which stays 0.
- Steering buttons send `SERVO60` / `SERVO120`. `TwoWD1M::handleCommand()`
  handles SERVO and calls `applyDrive()`, which reads its own `speed_` (0)
  and calls `motor->drive(Action::STOP, 0)`. So the steering press stops the
  motor; every 300 ms resend stops it again, and re-pressing FWD only runs
  until the next steering resend. They cannot move together.
- Page `holdInterval` is one global timer for all buttons: pressing steering
  cancels the FWD resend (and vice versa). Releasing throttle sends `S`,
  which in 2WD1M stops AND centres the servo. The steering STOP button is
  `attachHold('btn-steer-stop','stop')` -> `S` (full stop) instead of
  `SERVO90`.
- Resolve (car side, `WebPage.h` JS only, no radio/BT/WS code):
  1. Throttle sends signed `SPD<speed>` / `SPD-<speed>` using the current
     slider speed; throttle release and throttle STOP send `SPD0`.
  2. Steering keeps `SERVO<90 +/- limit>`; steering release and steering
     STOP send `SERVO90`.
  3. Two separate resend timers (throttle lane, steering lane) so both pads
     can be held together.
  This is the page part of the 3.0.25 change; it lives in firmware, so it
  goes in only after owner OK. Add a legacy guard in the car too (map F/B
  through the signed handler) so an old cached page cannot mix the paths.

### 8.3 Order

1. App: no change needed; explain 8.1 (car firmware).
2. Page: apply 8.2 in `WebPage.h` on the 3.0.23 base (test BT connect first).
3. Servo feel: apply 8.1 with the 306-5 brownout check.
