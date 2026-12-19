# 2WD1M Car — Motor/Steering Logic and Link Switching Analysis (2026-12-17)

Status: analysis only. No firmware code was changed for this document.
Base: `Genum_2WD1M_CAR_NEW` working tree at 2026-12-17 (FW 4.0.0 + RESTART handler).
Files read: `Genum_2WD1M_CAR_NEW.ino`, `TwoWD1M.cpp`, `L298NControl.cpp`,
`SteeringServo.cpp`, `ModeManager.cpp/.h`, `BluetoothComm.cpp`, `WebServerComm.cpp/.h`,
`Config.h`, plus the Remote app switch flow in `useControlHub.ts` / `DriveControls.tsx`.

---

## Part 1 — Motor and steering control

### 1.1 Command path

```
Remote app ─┬─ Bluetooth SPP ─> auxComm_ ─┐
            └─ WebSocket/HTTP ─> queue ───┴─> ModeManager::run() -> handleCommand()
                                               │  (signed 2WD1M handler first)
                                               v
                                       TwoWD1M::handleCommand()
                                         │ SPD<n>   : throttle (signed)
                                         │ SERVO<n> : steering angle
                                         │ S        : stop + centre
                                         v
                                       TwoWD1M::applyDrive()
                                         ├─ setMotorDemandPercent(mag)   (arms servo slew)
                                         ├─ commandSteering(90+dev-trim)
                                         └─ motor->drive(FORWARD/BACKWARD/STOP, mag)
```

- `SPD<n>`: n in −255..255. `0` stops. Magnitude is clamped to
  `MIN_SPEED=100 .. MAX_SPEED=255` in `applyDrive()`.
- `SERVO<n>`: 0..180, centre 90. Deviation from 90 is clamped to
  ±`steerLimit_` (10..60, default 30). Trim (±45) shifts the centre:
  `angle = 90 + deviation − trim`.
- `S` (single letter): `speed_ = 0`, `servo_ = 90`, motor stop, servo centre.
- The app sends `SPD` and `SERVO` as separate lines (left and right sticks are
  independent). Both go through `applyDrive()`, so each token re-applies the
  other axis with its current value.

### 1.2 Throttle (motor) behaviour

- One L298N channel drives the single motor (ENA 25, IN1 16, IN2 17).
  IN3/IN4/ENB (18/19/26) are driven too but the 2WD1M wiring uses one motor.
- `mapSpeedToDuty()`: duty floor is `MOTOR_MIN_DUTY_PERCENT = 60 %` at SPD=100
  and rises linearly to 100 % at SPD=255. So the slowest drive is 60 % duty,
  not a crawl. Deliberate (U-133: motor stall + "too slow" report).
- `L298NControl::drive()`:
  - `STOP`: immediate, non-ramped: duty 0 then all direction pins LOW.
  - Forward/backward from standstill: set pins, ramp 0 -> target duty in
    `MOTOR_SOFTSTART_MS = 250 ms`.
  - Direction change while moving: duty 0, wait
    `MOTOR_REVERSAL_DEADTIME_MS = 60 ms`, then set opposite pins and ramp.
  - Same command repeated (the app hold-resends every ~30 ms): early return,
    does not restart the ramp (U-133).
  - Speed change while moving: re-target the ramp from the current duty.
- Failsafe `FAILSAFE_TIMEOUT_MS = 2000`: no accepted command for 2 s -> motor
  STOP. Any accepted command (including `SPD0`, `S`, `SERVO<n>`, `TRIM`,
  `STEER`) refreshes the clock.
- Link loss (`checkFailsafe` edge): servo centre, `onLinkLost()` stops the
  motor, keeps the last speed, sends a final STATE, repaints the OLED.
- Low heap `< HEAP_CRITICAL_BYTES = 4000`: `motor.drive(STOP, 0)` every pass.

### 1.3 Steering (servo) behaviour

- Servo on GPIO 27, LEDC timer 1, channel 2, 50 Hz, 500..2500 µs, 16-bit.
- `SteeringServo::driveAngle()` (live drive path):
  - Clamps 0..180, sets `target_`.
  - Redundant-write guard: if angle equals last pulsed angle, no LEDC write.
  - No centre snap on this path (trim ±1..2 must be visible).
  - If motor demand < `SERVO_SLEW_TRIGGER_DUTY_PERCENT = 60`: apply at once.
  - If demand >= 60: store the target only; `service()` (called every loop pass)
    steps the horn by `SERVO_SLEW_STEP_DEG = 2°` every
    `SERVO_SLEW_STEP_MS = 10 ms` = 200°/s max.
- `setMotorDemandPercent(mag)` receives the raw SPD magnitude (100..255)
  clamped to 100. Because `MIN_SPEED = 100`, **every moving command arms the
  slew**. Steering while driving therefore always slews: 30° lock ≈ 150 ms,
  60° lock ≈ 300 ms.
- While stopped (mag 0) steering is instant.
- `writeAngle()` (used by `center()` and mode entry) snaps ±2° around 90 to
  exact 90 (`SERVO_CENTER_SNAP_DEG = 2`). `driveAngle()` skips the snap.
- Reverse and forward use the SAME steering mapping. There is no inversion when
  `speed_ < 0`. This matches a real car: wheel right, reversing, the front
  swings left and the tail goes right. It can feel "wrong" on a joystick; see
  recommendation R5.

### 1.4 Motor + steering together (the open 306-5 fault)

- Rail test 306-5 step 5 (drive + steering at the same time) is the remaining
  open 2WD fault; steps 1-4 pass. There is no voltmeter on site.
- Power tree: one 2S pack -> L298N (motor) and -> LM2596 5.35 V -> ESP32 + servo,
  with no recorded bulk capacitor on the 5 V rail and no separate servo supply.
- Current draw when both move: motor stall/start (L298N, direct from pack) +
  servo moving or holding against steering geometry (5 V rail) + ESP32 Wi-Fi
  TX peaks (up to ~240 mA). A 5.35 V buck set close to the ESP32's minimum
  leaves little margin for dips; a brownout reset follows.
- The 3.0.8 slew limit was added for exactly this. It helps, but slew is armed
  on every moving command and only slows the horn; it does not stop the motor
  ramp and the servo move from overlapping (the ramp is 250 ms and the horn
  starts immediately).
- 4.0.0/3.0.25 bench notes: `BROWNOUT` resets seen while idle with both links
  at ~25 kB heap and on drive + steer.

### 1.5 Motor/steering findings and recommendations

| # | Finding | Where | Suggested change (next session) |
|---|---|---|---|
| M1 | Failsafe stop stops the motor but leaves the steering servo at the last angle (only the link-loss edge calls `center()`). | `ModeManager::checkFailsafe()` | Decide: centre the servo on failsafe too (safe pose) or keep the angle. If centring, call `steeringServo_.center()` in the failsafe branch and document it. |
| M2 | Low-heap emergency stop runs `delay(50)` every loop pass while heap < 4 kB, slowing the loop that would otherwise recover heap. | `.ino` loop | Rate-limit (e.g. stop once, then every 250 ms) without removing the stop. |
| M3 | Combined drive + steer still can brownout (306-5 step 5). | Hardware + `TwoWD1M::applyDrive`, `SteeringServo` | First hardware: add bulk capacitor (>=1000 µF) on the 5 V rail at the servo/ESP32, and check battery sag. Then firmware option: hold servo slew start until the 250 ms motor ramp finishes, or drop slew step to 1°/10 ms while ramping. Measure with a tethered serial log (brownout count + `[BOOT]` lines). Do NOT lower the brownout detector. |
| M4 | Servo holds position with continuous pulses even with no command (holding current adds to the rail at idle). | `SteeringServo` | Optional: after a long idle with motor stopped, cut PWM pulses (detach) so the servo draws nothing; re-arm on next command. Test that the horn does not drop/creep. Only if the race is hardware-safe. |
| M5 | Reverse steering direction is not inverted; stick right = wheel right both ways (car arcs left when reversing). | `TwoWD1M::applyDrive()` | Owner decision: keep real-car behaviour, or invert deviation sign when `speed_ < 0` so "stick right = car goes right". If changed, add a bench test line for reverse steering. |
| M6 | `MOTOR_MIN_DUTY_PERCENT = 60` means the slowest speed is fast; beginner control depends on the app stick deflection only down to 60 % duty. | `Config.h`, `L298NControl.cpp` | Consider a lower floor (e.g. 40 %) or a separate "beginner" duty curve. Needs a bench test on a loaded floor, not on blocks. |
| M7 | App-side check: the new "Max steering" cap (`safetyLimits.maxSteerDeviation`) is ignored for 2WD1M because `DriveControls` prefers the non-null `steerLimit` prop (`maxSteer = steerLimit != null ? steerLimit : limits.maxSteerDeviation`), and `handleRightJoy` clamps to `steerLimit`. Max speed cap works (`maxSignedDrive`). | `genumsolutions-remote`/`app` `DriveControls.tsx` | In the app, use `Math.min(steerLimit, limits.maxSteerDeviation)` for the joystick clamp, or send `STEER;<cap>` to the car when the cap is lowered (the cap function currently sends `STEER` only when `steerLimit > next`). Verify with the phone. |

---

## Part 2 — Bluetooth / Wi-Fi switching and reconnecting

### 2.1 Model (U-129 exclusive link ownership, both transports offered)

Both transports default ON (`botcfg/t_wifi`, `botcfg/t_bt`). In `loop()`:

1. `arbitrateLinkOwnership()` picks one owner:
   - `wifiLive = hasWsClients() || staJoinInProgress()` -> **Wi-Fi owner**:
     `btComm.stop()`, `btUp = false`, `btParked = true`,
     `setOtherLinkParked(true)` (app shows LINKCAP 0 for the sibling).
   - `btLive = btUp && btComm.connected()` -> **BT owner**:
     `radioOffForBt()` = `suspendAP()` (stop HTTP server, close WS, stop mDNS,
     `softAPdisconnect(true)`), `WiFi.disconnect(true)`, `WiFi.mode(WIFI_OFF)`,
     `radioDown_ = true`; `wifiParked = true`.
   - Nothing live for `LINK_OWNER_HOLD_MS = 250 ms` -> both offered again.
     Wi-Fi returns through `radioOnAfterBt()` (mode AP_STA, `startOwnAP()`,
     owed router rejoin via `rejoinNetwork()`, `resumeAP()`). BT is re-raised
     by the transport chain (`ensureBtAdvertising()`, 2 s retry cadence).
2. The transport-enforcement chain then raises whatever a toggle allows, with:
   - BT held during `bootJoinBusy()` / `staJoinInProgress()`;
   - `admitSecondLink()` heap guard when a second live client would appear;
   - `webUp` stays true while the radio is parked (the park is not the owner's
     OFF switch); `handle()` is skipped while `radioDown()`.
3. Wi-Fi work (`webServerComm.handle()`) runs only when `webUp && !radioDown()`.

Liveness proof:
- BT: `connected()` = `started_ && SerialBT.hasClient() && !sppWedged()`.
  `sppWedged()` = no byte moved in either direction for
  `BT_SPP_STALL_MS = 30 s` (STATE is broadcast every 1.5 s, so a live socket
  stays fresh). Prolonged drop: `BT_HARD_RESTART_MS = 120 s` -> `btComm.restart()`
  (60 s throttle, never resets the car; F-60).
- Wi-Fi: `hasWsClients()` (true "page/app open"), plus a 2 s grace
  (`lastLinkUpMs_`) and joined-router state inside `connected()`.

App switching sequence (Remote/Pro `useControlHub.ts`):
- Wi-Fi -> BT: send `LINK;DROP;WIFI`, close WS, dial BT.
- BT -> Wi-Fi: send `LINK;DROP;BT`, close SPP, dial WS about 350 ms later.
- Car `LINK;DROP*` handler (`.ino` systemCommandHook): `markClientDropped()`
  on both transports, `resumeAP()`, `onLinkLost()`, reply `LINK;DROPPED`,
  `sendState()`.

Boot order (`.ino setup()`): OLED -> Wi-Fi `beginAlwaysOn()` in AP_STA ->
`armBootAutoJoin()` if stored router + `boot_autojoin` ON -> BT
`ensureBtAdvertising()` only once the boot join attempt resolved -> servo after
200 ms -> motor after 250 ms. Both links up leaves ~21-25 kB free heap.

Own hotspot: AP name `2WD1MCar_WiFi`, subnet 192.168.245.1/24 (avoids the
phone-hotspot 192.168.4.x collision). AP stays up while on a router
(`updateApPowerPolicy` no longer parks it). `startOwnAP()` refuses while the
STA is busy (`staBusy()`), retried by `handle()` every `AP_RETRY_INTERVAL_MS`.

### 2.2 Link findings and recommendations

| # | Finding | Where | Suggested change (next session) |
|---|---|---|---|
| L1 | **BT -> Wi-Fi handover race.** When BT owns the link, `radioOffForBt()` set `radioDown_ = true`. The app sends `LINK;DROP;BT`; the handler calls `resumeAP()`, which restarts the AP and HTTP/WS servers, **but `radioDown_` stays true**. `loop()` skips `handle()` while `radioDown_` is true, so HTTP/WS cannot complete until the BT drop is seen, the 250 ms hold passes, and `radioOnAfterBt()` clears `radioDown_`. The app dials WS ~350 ms after closing BT and can hit a dead listener on its first try. | `.ino` `LINK;DROP` handler; `WebServerComm::resumeAP()` | In the `LINK;DROP` handler use the radio-return path (`radioOnAfterBt()`) when `radioDown()` is true, or clear `radioDown_` inside `resumeAP()`. Add a serial-log test: BT connected -> app switch to Wi-Fi -> check `[LINK] Wi-Fi radio ON` appears before the WS dial reaches the car. |
| L2 | **`markClientDropped()` does not make `connected()` false at once.** It sets `attached_ = false`, but the next `connected()` call re-arms `attached_` while `SerialBT.hasClient()` is still true (phone may hold the SPP socket briefly). Until the phone really closes BT (or 30 s stall), the car keeps BT as owner and keeps Wi-Fi off. | `BluetoothComm.cpp` `markClientDropped()` / `connected()` | Add a short latch (e.g. `dropLatchUntilMs_`, a few seconds) so `connected()` returns false after an app-requested drop until `hasClient()` goes false and a new client attaches. Clears the handover wait. |
| L3 | `WebServerComm::connected()` returns true when the STA is joined to a router, even with no app/WS client open. That is deliberate for link status, but `isConnectedNow()` (OLED, failsafe edge) therefore shows "connected" on a router with nobody driving. The 2 s command failsafe still stops the motor. | `WebServerComm::connected()` | Accept as design, document it. No change unless the OLED wording misleads the owner. |
| L4 | When the car is on a router and BT tries to connect, `arbitrateLinkOwnership()` sees `btLive` and turns the whole Wi-Fi radio OFF (dropping the router lease) and later rejoins through the owed-rejoin path. A router rejoin on every BT connect/disconnect costs time and may fail on a weak router. | `arbitrateLinkOwnership()`, `radioOffForBt()` / `radioOnAfterBt()` | Already has the `pendingRejoin_` logic; verify in a test that the rejoin succeeds after a BT session on the owner's router. Consider keeping Wi-Fi parked (AP off) instead of full `WIFI_OFF` when on a router if heap allows; measure heap first. |
| L5 | `LINK;DROP;WIFI` (Wi-Fi -> BT) path: `ws.disconnect()` + `markClientDropped()` + `resumeAP()` (no-op, radio not down) then on the Wi-Fi-live edge the next arbitration parks BT off / unpark after 250 ms. This is fine; verify the app's BT dial succeeds on the first or second try (app side now has connect-join + retry). | `.ino`, app `sppService.ts` | Add to the next device test: Wi-Fi -> BT and BT -> Wi-Fi ten times in a row; count failures. |
| L6 | Both links up leaves 21-25 kB free heap; the status broadcast can defer under pressure (time-boxed, recovers). | `WebServerComm.cpp` | No change needed; keep watching `free=` values in serial logs when adding features. |

---

## Part 3 — Suggested next-session order

1. **L1 + L2** (small, firmware only): clear `radioDown_` on the app-requested
   drop, and latch a dropped client. Build (manual two-step build works, see
   SESSION_LOG 2026-12-17), flash 2WD, capture the switch log.
2. **R5 (M5) owner decision**: reverse steering inversion yes/no. Then M1
   (failsafe centres steering?) — both are one-line decisions.
3. **M3 hardware check first**: capacitor on the 5 V rail / check battery sag;
   then firmware ramp-vs-slew timing if needed. Rail test 306-5 steps 5.
4. **M7 app fix**: Max steering cap must also limit the 2WD1M joystick or send
   `STEER` on cap change. Do in Pro and Remote together, run tests, push.
5. M2, M4, M6 as lower priority polish.

Test notes for the next session:
- Serial capture at 115200, look for `[LINK]`, `[CMD]`, `[BOOT]`, `[POWER]`,
  `[BT]`, `BROWNOUT`.
- Do NOT flash the merged bin; app image goes at `0x10000`
  (`flash-2wd.sh`, MAC must be `08:f9:e0:e3:75:58`).
- Car repos are still not pushed (owner rule: wait for the word).

---

## Appendix — Key constants (2WD1M, Config.h / WebServerComm.h)

| Constant | Value | Effect |
|---|---|---|
| `MIN_SPEED` / `MAX_SPEED` | 100 / 255 | SPD magnitude clamp |
| `MOTOR_MIN_DUTY_PERCENT` | 60 | duty at SPD=100 |
| `MOTOR_SOFTSTART_MS` | 250 | ramp time |
| `MOTOR_REVERSAL_DEADTIME_MS` | 60 | pause before reverse |
| `FAILSAFE_TIMEOUT_MS` | 2000 | motor stops without commands |
| `STATE_INTERVAL_MS` | 1500 | STATE broadcast while connected |
| `STEER_LIMIT_MIN/MAX/DEFAULT` | 10 / 60 / 30 | deviation clamp |
| `SERVO_SLEW_TRIGGER_DUTY_PERCENT` | 60 | slew armed at/above |
| `SERVO_SLEW_STEP_DEG` / `_MS` | 2° / 10 ms | 200°/s while moving |
| `SERVO_CENTER_SNAP_DEG` | 2 | center snap (writeAngle only) |
| `BT_SPP_STALL_MS` | 30000 | BT counted down after no traffic |
| `BT_HARD_RESTART_MS` | 120000 | BT stack restart after drop |
| `LINK_OWNER_HOLD_MS` | 250 | wait before reopening parked link |
| `HEAP_CRITICAL_BYTES` | 4000 | emergency motor stop floor |
